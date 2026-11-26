#include "pattern.h"

namespace pattern {
static int HexValue(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

std::optional<Bytes> Parse(std::string_view text) {
    Bytes out;
    size_t i = 0;
    while (i < text.size()) {
        char c = text[i];
        if (c == ' ') { ++i; continue; }
        if (c == '?') {
            out.emplace_back(std::nullopt);
            i += (i + 1 < text.size() && text[i + 1] == '?') ? 2 : 1;
            continue;
        }
        if (i + 1 >= text.size()) return std::nullopt;
        int hi = HexValue(text[i]), lo = HexValue(text[i + 1]);
        if (hi < 0 || lo < 0) return std::nullopt;
        if (i + 2 < text.size() && text[i + 2] != ' ') return std::nullopt;  // tokens must be 2 hex digits
        out.emplace_back(static_cast<uint8_t>(hi * 16 + lo));
        i += 2;
    }
    if (out.empty()) return std::nullopt;
    return out;
}

std::vector<size_t> FindAll(const uint8_t* data, size_t size, const Bytes& pat, size_t maxMatches) {
    std::vector<size_t> hits;
    if (pat.empty() || size < pat.size()) return hits;
    for (size_t i = 0; i + pat.size() <= size; ++i) {
        bool ok = true;
        for (size_t j = 0; j < pat.size(); ++j) {
            if (pat[j] && data[i + j] != *pat[j]) { ok = false; break; }
        }
        if (ok) {
            hits.push_back(i);
            if (hits.size() >= maxMatches) break;
        }
    }
    return hits;
}
}  // namespace pattern
