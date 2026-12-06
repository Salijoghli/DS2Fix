// patchcheck: verifies every PatchSpec in src/patches.h against Darksiders2.exe on disk, without running the
// game. For each patch:
//   - the pattern parses and matches exactly once in executable sections
//   - the hooked instruction is at the expected RVA
//   - the first 5+ bytes at the hook decode cleanly and don't run off the end of the function
//   - the skip target (if any) is reached exactly by decoding forward from the hook, i.e. it is an
//     instruction boundary in the same straight-line code
// Usage: patchcheck [path\to\Darksiders2.exe]   (default: DS2_EXE env var, then the Steam install path)
// Exit code 0 = all good, 1 = at least one failure, 2 = couldn't read the exe.

#include <windows.h>

#include <Zydis/Zydis.h>

#include <algorithm>
#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <string>
#include <thread>
#include <vector>

#include "patches.h"
#include "pattern.h"

namespace {
struct Section {
    std::string name;
    uint32_t rva, vsize, raw, rawSize;
    bool exec;
};

struct Image {
    std::vector<uint8_t> file;
    std::vector<Section> sections;

    const uint8_t* AtRva(uint32_t rva, size_t* avail) const {
        for (auto& s : sections)
            if (rva >= s.rva && rva < s.rva + s.rawSize) {
                *avail = s.rawSize - (rva - s.rva);
                return file.data() + s.raw + (rva - s.rva);
            }
        return nullptr;
    }
};

bool Load(const std::string& path, Image& img) {
    std::ifstream f(path, std::ios::binary);
    if (!f) return false;
    img.file.assign(std::istreambuf_iterator<char>(f), {});
    if (img.file.size() < sizeof(IMAGE_DOS_HEADER)) return false;
    auto dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(img.file.data());
    if (dos->e_magic != IMAGE_DOS_SIGNATURE) return false;
    auto nt = reinterpret_cast<const IMAGE_NT_HEADERS64*>(img.file.data() + dos->e_lfanew);
    if (nt->Signature != IMAGE_NT_SIGNATURE || nt->FileHeader.Machine != IMAGE_FILE_MACHINE_AMD64) return false;
    auto sec = IMAGE_FIRST_SECTION(nt);
    for (int i = 0; i < nt->FileHeader.NumberOfSections; ++i, ++sec) {
        char name[9]{};
        memcpy(name, sec->Name, 8);
        img.sections.push_back({name, sec->VirtualAddress, sec->Misc.VirtualSize, sec->PointerToRawData,
                                sec->SizeOfRawData, (sec->Characteristics & IMAGE_SCN_MEM_EXECUTE) != 0});
    }
    return true;
}

bool EndsFunction(const ZydisDecodedInstruction& ins) {
    return ins.mnemonic == ZYDIS_MNEMONIC_RET || ins.mnemonic == ZYDIS_MNEMONIC_INT3 ||
           ins.mnemonic == ZYDIS_MNEMONIC_JMP && ins.operand_count_visible == 1 && !(ins.attributes & ZYDIS_ATTRIB_IS_RELATIVE);
}

// Patches are checked on several threads; each one's lines go to its own buffer, printed in table order at the end.
std::atomic<int> g_failures = 0;
thread_local std::string* g_out = nullptr;
template <class... A>
void Print(const char* fmt, A... a) {
    char buf[256];
    std::snprintf(buf, sizeof buf, fmt, a...);
    *g_out += buf;
}
void Fail(const PatchSpec& p, const std::string& why) {
    Print("  FAIL %s: %s\n", p.name, why.c_str());
    ++g_failures;
}

void Check(const Image& img, const ZydisDecoder& dec, const PatchSpec& p) {
    auto pat = pattern::Parse(p.pattern);
    if (!pat) return Fail(p, "pattern does not parse");

    std::vector<uint32_t> matches;
    for (auto& s : img.sections) {
        if (!s.exec) continue;
        for (size_t off : pattern::FindAll(img.file.data() + s.raw, s.rawSize, *pat, 4))
            matches.push_back(s.rva + static_cast<uint32_t>(off));
    }
    if (matches.empty()) return Fail(p, "pattern not found");
    if (matches.size() > 1) return Fail(p, "pattern matches " + std::to_string(matches.size()) + " times");

    uint32_t hook = matches[0] + p.hookOffset;
    if (hook != p.expectedRva) {
        char buf[96];
        std::snprintf(buf, sizeof buf, "hook at RVA %#x, expected %#x", hook, p.expectedRva);
        return Fail(p, buf);
    }

    size_t avail = 0;
    const uint8_t* code = img.AtRva(hook, &avail);
    if (!code) return Fail(p, "hook RVA not in file");

    // The mid hook overwrites 5 bytes; those instructions must decode and stay inside the function.
    size_t pos = 0;
    while (pos < 5) {
        ZydisDecodedInstruction ins;
        if (ZYAN_FAILED(ZydisDecoderDecodeInstruction(&dec, nullptr, code + pos, avail - pos, &ins)))
            return Fail(p, "undecodable instruction at hook");
        if (EndsFunction(ins)) return Fail(p, "function ends inside the 5 hook bytes");
        pos += ins.length;
    }

    if (p.skipOffset) {
        if (p.skipOffset < 0) return Fail(p, "backward skip targets are not supported by this check");
        pos = 0;
        while (pos < static_cast<size_t>(p.skipOffset)) {
            ZydisDecodedInstruction ins;
            if (ZYAN_FAILED(ZydisDecoderDecodeInstruction(&dec, nullptr, code + pos, avail - pos, &ins)))
                return Fail(p, "undecodable instruction before skip target");
            if (EndsFunction(ins)) return Fail(p, "function ends before skip target");
            pos += ins.length;
        }
        if (pos != static_cast<size_t>(p.skipOffset)) {
            char buf[96];
            std::snprintf(buf, sizeof buf, "skip target +%#x is not an instruction boundary (nearest +%#zx)",
                          p.skipOffset, pos);
            return Fail(p, buf);
        }
    }
    if (p.skipOffset)
        Print("  ok   %-36s RVA %#x -> skip RVA %#x\n", p.name, hook, hook + p.skipOffset);
    else
        Print("  ok   %-36s RVA %#x\n", p.name, hook);
}
}  // namespace

int main(int argc, char** argv) {
    std::string path;
    if (argc > 1) path = argv[1];
    else if (const char* env = std::getenv("DS2_EXE")) path = env;
    else {
        std::printf("usage: patchcheck <path to Darksiders2.exe> (or set DS2_EXE); build.bat finds it in Steam\n");
        return 2;
    }

    Image img;
    if (!Load(path, img)) {
        std::printf("patchcheck: cannot read a 64-bit PE at %s\n", path.c_str());
        return 2;
    }
    ZydisDecoder dec;
    ZydisDecoderInit(&dec, ZYDIS_MACHINE_MODE_LONG_64, ZYDIS_STACK_WIDTH_64);

    std::printf("patchcheck: %s\n", path.c_str());
    // Half the CPU threads, like build.bat's compile.
    std::vector<std::string> out(patches::kAll.size());
    std::atomic<size_t> next = 0;
    std::vector<std::thread> threads(std::max(1u, std::thread::hardware_concurrency() / 2));
    for (auto& t : threads)
        t = std::thread([&] {
            for (size_t i; (i = next++) < patches::kAll.size();) {
                g_out = &out[i];
                Check(img, dec, patches::kAll[i]);
            }
        });
    for (auto& t : threads) t.join();
    for (auto& lines : out) std::fputs(lines.c_str(), stdout);
    int failures = g_failures;
    std::printf("%s: %zu patches, %d failed\n", failures ? "FAILED" : "PASSED", patches::kAll.size(), failures);
    return failures ? 1 : 0;
}
