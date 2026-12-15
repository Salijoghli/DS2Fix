#include <doctest/doctest.h>

#include <string>
#include <vector>

#include "diaglogic.h"

using namespace diaglogic;

TEST_CASE("diag: stamps") {
    DateTime t{2026, 11, 30, 15, 20, 21};
    CHECK(Stamp(t) == "2026-11-30_15-20-21");
    CHECK(IsStamp(L"2026-11-30_15-20-21"));
    CHECK_FALSE(IsStamp(L"2026-11-30 15-20-21"));
    CHECK_FALSE(IsStamp(L"2026-11-30_15-20-2"));
    CHECK(IsStampedName(L"DS2Fix_crash_2026-11-30_15-20-21.dmp", L"DS2Fix_crash_", L".dmp"));
    CHECK_FALSE(IsStampedName(L"DS2Fix_crash.dmp", L"DS2Fix_crash_", L".dmp"));
    CHECK_FALSE(IsStampedName(L"DS2Fix_hang_2026-11-30_15-20-21.dmp", L"DS2Fix_crash_", L".dmp"));
}

TEST_CASE("diag: log rotation keeps the last 5 runs") {
    auto r = RotationPlan(L"C:\\g\\DS2Fix", L".log", 5);
    CHECK(r.remove == L"C:\\g\\DS2Fix.4.log");
    REQUIRE(r.renames.size() == 4);
    CHECK(r.renames[0] == std::pair<std::wstring, std::wstring>{L"C:\\g\\DS2Fix.3.log", L"C:\\g\\DS2Fix.4.log"});
    CHECK(r.renames[1] == std::pair<std::wstring, std::wstring>{L"C:\\g\\DS2Fix.2.log", L"C:\\g\\DS2Fix.3.log"});
    CHECK(r.renames[2] == std::pair<std::wstring, std::wstring>{L"C:\\g\\DS2Fix.1.log", L"C:\\g\\DS2Fix.2.log"});
    CHECK(r.renames[3] == std::pair<std::wstring, std::wstring>{L"C:\\g\\DS2Fix.log", L"C:\\g\\DS2Fix.1.log"});
    // No rename targets a file that is still to be moved later.
    for (size_t i = 0; i < r.renames.size(); ++i)
        for (size_t j = i + 1; j < r.renames.size(); ++j) CHECK(r.renames[i].second != r.renames[j].first);
    auto one = RotationPlan(L"x", L".log", 1);
    CHECK(one.remove == L"x.log");
    CHECK(one.renames.empty());
    CHECK(RotatedName(L"DS2Fix", L".log", 0) == L"DS2Fix.log");
    CHECK(RotatedName(L"DS2Fix", L".log", 3) == L"DS2Fix.3.log");
}

TEST_CASE("diag: dump pruning keeps the newest") {
    std::vector<std::wstring> names = {
        L"DS2Fix_crash_2026-11-30_15-20-21.dmp", L"DS2Fix_crash_2026-11-29_09-00-00.dmp",
        L"DS2Fix_crash_2026-12-01_00-00-01.dmp", L"DS2Fix_crash_2025-01-01_00-00-00.dmp",
        L"DS2Fix_crash_2026-11-30_15-20-22.dmp", L"DS2Fix_crash_2026-11-30_08-00-00.dmp",
        L"DS2Fix_crash.dmp",  // old single name: never pruned
        L"DS2Fix_hang_2020-01-01_00-00-00.dmp",  // other kind
    };
    auto del = PruneOldest(names, L"DS2Fix_crash_", L".dmp", 5);
    REQUIRE(del.size() == 1);
    CHECK(del[0] == L"DS2Fix_crash_2025-01-01_00-00-00.dmp");
    CHECK(PruneOldest(names, L"DS2Fix_crash_", L".dmp", 3).size() == 3);
    CHECK(PruneOldest(names, L"DS2Fix_hang_", L".dmp", 5).empty());
    auto newest = Newest(names, L"DS2Fix_crash_", L".dmp", 2);
    REQUIRE(newest.size() == 2);
    CHECK(newest[0] == L"DS2Fix_crash_2026-12-01_00-00-01.dmp");
    CHECK(newest[1] == L"DS2Fix_crash_2026-11-30_15-20-22.dmp");
}

TEST_CASE("diag: warning classification") {
    CHECK(Classify("Camera: distance (max) hooked at 0x14017f5b4") == Level::Info);
    CHECK(Classify("FOV: failed to hook 0x1400") == Level::Warning);
    CHECK(Classify("worldmap.zoom: pattern not found or ambiguous") == Level::Warning);
    CHECK(Classify("Lighting: NOT applied (light submit code not found), lights unchanged") == Level::Warning);
    CHECK(Classify("Exception (first chance): code 0xc0000005 at x") == Level::Warning);
    CHECK(Classify("CRASH: code 0xc0000005 at Darksiders2.exe+0x1") == Level::Error);
    CHECK(Classify("HANG: the game has not finished a frame for 10 s") == Level::Error);
    CHECK(Classify("ERROR: x") == Level::Error);
    CHECK(Classify("WARNING: x") == Level::Warning);
    CHECK(Classify("BackupTest: FAIL folder") == Level::Info);  // probes report their own result
    CHECK(Classify("Cursor: game window active, gameplay ui_hud/hud: hidden") == Level::Info);
}

TEST_CASE("diag: anonymisation") {
    auto rules = UserRules("C:\\Users\\Jo Smith", "Jo Smith", "DESKTOP-AB12");
    std::string text =
        "[1] Game C:\\Users\\Jo Smith\\Games\\DS2\\Darksiders2.exe\n"
        "[2] options c:/users/jo smith/Documents/My Games/Darksiders2/12345678/options.dopt\n"
        "[3] escaped C:\\\\Users\\\\Jo Smith\\\\AppData\n"
        "[4] User Name: Jo Smith, Computer: DESKTOP-AB12\n"
        "[5] E:\\Steam\\userdata\\12345678\\388410\\remote\\options.dopt\n"
        "[6] steam id 76561197972611406 and 765611979726114061 (not one)\n"
        "[7] Jo Smithson stays\n";
    std::string out = Anonymise(text, rules, {"12345678"});
    CHECK(out.find("Jo Smith\\") == std::string::npos);
    CHECK(out.find("%USERPROFILE%\\Games\\DS2\\Darksiders2.exe") != std::string::npos);
    CHECK(out.find("%USERPROFILE%/Documents/My Games/Darksiders2/<steamid>/options.dopt") != std::string::npos);
    CHECK(out.find("escaped %USERPROFILE%\\\\AppData") != std::string::npos);
    CHECK(out.find("User Name: <user>, Computer: <computer>") != std::string::npos);
    CHECK(out.find("userdata\\<steamid>\\388410") != std::string::npos);
    CHECK(out.find("steam id <steamid> and 765611979726114061") != std::string::npos);
    CHECK(out.find("Jo Smithson stays") != std::string::npos);  // whole words only
    CHECK(out.find("12345678") == std::string::npos);
    // Short names are left alone (too likely to hit ordinary words).
    CHECK(UserRules("", "Al", "PC").empty());
}

TEST_CASE("diag: store-only zip round trip") {
    ZipWriter z(DateTime{2026, 11, 30, 15, 20, 21});
    z.Add("summary.txt", std::string("hello\r\n"));
    std::string big(100000, 'x');
    big[500] = 'y';
    z.Add("DS2Fix.log", big);
    z.Add("empty.txt", std::string());
    auto& bytes = z.Finish();
    auto e = ReadZip(bytes.data(), bytes.size());
    REQUIRE(e.size() == 3);
    CHECK(e[0].name == "summary.txt");
    CHECK(e[0].size == 7);
    CHECK(e[1].name == "DS2Fix.log");
    CHECK(e[1].size == 100000);
    CHECK(e[2].name == "empty.txt");
    for (auto& x : e) CHECK(x.ok);
    // A changed byte fails the CRC.
    auto broken = bytes;
    broken[200] ^= 1;  // inside DS2Fix.log's data
    auto b = ReadZip(broken.data(), broken.size());
    REQUIRE(b.size() == 3);
    CHECK_FALSE(b[1].ok);
    CHECK(Crc32(reinterpret_cast<const uint8_t*>("123456789"), 9) == 0xCBF43926u);
}

TEST_CASE("diag: report text for Notepad") {
    // BOM, CRLF, no NULs / control bytes (wevtutil's text had stray NULs: Notepad guessed UTF-16).
    static const char kRaw[] = "Event[0]\n  Level: Information\0\r\n  Opcode: Info\0\0\rX\tY";
    std::string in(kRaw, sizeof kRaw - 1);
    std::string out = NotepadText(in);
    CHECK(out == "\xEF\xBB\xBF" "Event[0]\r\n  Level: Information\r\n  Opcode: Info\r\nX\tY");
    CHECK(out.find('\0') == std::string::npos);
    CHECK(NotepadText(out) == out);  // a mark is not doubled, CRLF stays CRLF
    CHECK(NotepadText("") == "\xEF\xBB\xBF");
    CHECK(IsUtf8("plain"));
    CHECK(IsUtf8("caf\xC3\xA9"));
    CHECK_FALSE(IsUtf8("caf\xE9"));          // OEM / ANSI byte
    CHECK_FALSE(IsUtf8("end\xC3"));          // cut sequence
    CHECK(LooksUtf16(std::string("E\0v\0e\0n\0t\0[\0", 12)));
    CHECK(LooksUtf16("\xFF\xFE"));
    CHECK_FALSE(LooksUtf16(std::string("Event[0]\r\n  Level: Information\0\r\n", 33)));
    // The computer name becomes <computer> even when it equals the user name.
    std::string ev = "  User Name: NT AUTHORITY\\SYSTEM\r\n  Computer: JOHN\r\n  Description: x\r\n";
    CHECK(MaskField(ev, "Computer:", "<computer>") ==
          "  User Name: NT AUTHORITY\\SYSTEM\r\n  Computer: <computer>\r\n  Description: x\r\n");
    CHECK(DumpWrittenName("Crash dump written: DS2Fix_crash_2026-11-30_15-20-21.dmp (next to the game)") ==
          "DS2Fix_crash_2026-11-30_15-20-21.dmp");
    CHECK(DumpWrittenName("Hang dump written: DS2Fix_hang_2026-11-30_18-20-11.dmp") ==
          "DS2Fix_hang_2026-11-30_18-20-11.dmp");
    CHECK(DumpWrittenName("Hang dump failed (5)").empty());
}

TEST_CASE("diag: hang watch counts a beat that stands still") {
    HangWatch w;
    HangInput in;
    // Startup: no beat yet (0) still counts, so a hang before the first frame is seen.
    for (int i = 0; i < 15; ++i) {
        in.dt = 0.5;
        CHECK(StepHang(w, in) == HangStep::None);
    }
    in.dt = 0.5;
    CHECK(StepHang(w, in) == HangStep::Hang);  // 16 x 0.5 = 8 s
    CHECK(w.inHang);
    CHECK(StepHang(w, in) == HangStep::None);  // reported once
    in.beat = 1;
    CHECK(StepHang(w, in) == HangStep::Over);
    CHECK(w.overAfter == doctest::Approx(8.5));
    CHECK(w.stall == 0);
    CHECK(StepHang(w, in) == HangStep::None);
}

TEST_CASE("diag: hang watch limits") {
    HangWatch w;
    w.beat = 5;
    HangInput in{5, 0.5, true, false};
    // Loading: 30 s.
    for (int i = 0; i < 59; ++i) CHECK(StepHang(w, in) == HangStep::None);
    CHECK(StepHang(w, in) == HangStep::Hang);

    // A moving beat never hangs.
    HangWatch m;
    for (uint64_t b = 1; b < 100; ++b) CHECK(StepHang(m, {b, 0.5, false, false}) == HangStep::None);

    // Gaps over kHangMaxStep (PC asleep) and ignored checks (debugger, closing) add nothing.
    HangWatch s;
    CHECK(StepHang(s, {0, 60.0, false, false}) == HangStep::None);
    CHECK(StepHang(s, {0, 0.5, false, true}) == HangStep::None);
    CHECK(StepHang(s, {0, -1.0, false, false}) == HangStep::None);
    CHECK(s.stall == 0);
    CHECK(StepHang(s, {0, 2.0, false, false}) == HangStep::None);
    CHECK(s.stall == doctest::Approx(2.0));

    // Background: the input has no focus flag at all; the same 8 s apply.
    CHECK(HangLimit(false) == kHangSeconds);
    CHECK(kHangSeconds == 8.0);
}

TEST_CASE("diag: CPU verdict of a stalled thread") {
    CHECK(std::string(CpuVerdict(7.9, 8.0)).starts_with("spinning"));
    CHECK(std::string(CpuVerdict(0.0, 8.0)).starts_with("blocked"));
    CHECK(std::string(CpuVerdict(3.0, 8.0)) == "partly running");
    CHECK(std::string(CpuVerdict(1.0, 0.0)) == "unknown");
}

TEST_CASE("diag: a start held in the background is logged once") {
    SlowStart s;
    CHECK_FALSE(StepSlowStart(s, 10, false, true, false));   // too early
    CHECK_FALSE(StepSlowStart(s, 31, false, true, true));    // window active: the player sees it
    CHECK_FALSE(StepSlowStart(s, 31, false, false, false));  // no frames: the hang watch's case
    CHECK(StepSlowStart(s, 31, false, true, false));
    CHECK_FALSE(StepSlowStart(s, 40, false, true, false));   // once
    SlowStart t;
    CHECK_FALSE(StepSlowStart(t, 5, true, true, false));      // the title came: done
    CHECK_FALSE(StepSlowStart(t, 60, false, true, false));
}

TEST_CASE("Crash log: no first-chance dump for an execute fault DS2Fix called into") {
    CHECK(FirstChanceDump(true, false, false));   // a fault in game code
    CHECK(FirstChanceDump(true, false, true));    // a read / write fault in game code DS2Fix called
    CHECK(FirstChanceDump(true, true, false));    // the game jumping onto data itself
    CHECK_FALSE(FirstChanceDump(true, true, true));  // DS2Fix calling a stale vtable (caught in its __try)
    CHECK_FALSE(FirstChanceDump(false, false, false));  // outside the exe: logged only
}
