#pragma once

#include <algorithm>
#include <cctype>
#include <string>
#include <string_view>

namespace CommandSearch {

// Normalize common accented Latin vowels so Italian labels are also found without accents.
inline std::string Fold(std::string_view text)
{
    std::string out;
    out.reserve(text.size());
    for (size_t i = 0; i < text.size(); ++i) {
        const unsigned char c = static_cast<unsigned char>(text[i]);
        if (c == 0xc3 && i + 1 < text.size()) {
            const unsigned char next = static_cast<unsigned char>(text[i + 1]);
            char vowel = 0;
            if ((next >= 0x80 && next <= 0x85) || (next >= 0xa0 && next <= 0xa5)) vowel = 'a';
            else if ((next >= 0x88 && next <= 0x8b) || (next >= 0xa8 && next <= 0xab)) vowel = 'e';
            else if ((next >= 0x8c && next <= 0x8f) || (next >= 0xac && next <= 0xaf)) vowel = 'i';
            else if ((next >= 0x92 && next <= 0x96) || (next >= 0xb2 && next <= 0xb6)) vowel = 'o';
            else if ((next >= 0x99 && next <= 0x9c) || (next >= 0xb9 && next <= 0xbc)) vowel = 'u';
            if (vowel) { out += vowel; ++i; continue; }
        }
        out += static_cast<char>(std::tolower(c));
    }
    return out;
}

inline bool Boundary(const std::string& text, size_t pos)
{
    return pos == 0 || !std::isalnum(static_cast<unsigned char>(text[pos - 1]));
}

inline int TokenScore(const std::string& text, const std::string& token)
{
    if (text == token) return 1000;
    int best = -1;
    for (size_t p = text.find(token); p != std::string::npos; p = text.find(token, p + 1))
        best = std::max(best, (p == 0 ? 850 : Boundary(text, p) ? 750 : 600) - int(std::min(p, size_t(100))));
    if (best >= 0) return best;

    // Ordered subsequences allow short mnemonics (e.g. "xprt" for export).
    size_t cursor = 0, first = 0, last = 0;
    int boundaries = 0;
    for (size_t i = 0; i < token.size(); ++i) {
        const size_t p = text.find(token[i], cursor);
        if (p == std::string::npos) return -1;
        if (i == 0) first = p;
        boundaries += Boundary(text, p) ? 1 : 0;
        last = p;
        cursor = p + 1;
    }
    return 200 + boundaries * 20 - int(std::min(last - first + 1 - token.size(), size_t(100)));
}

// All query words must match; labels rank above metadata and bilingual aliases.
inline int Score(std::string_view query, std::string_view label, std::string_view detail, std::string_view aliases)
{
    const std::string q = Fold(query), l = Fold(label), d = Fold(detail), a = Fold(aliases);
    int total = 0;
    for (size_t pos = 0; pos < q.size();) {
        while (pos < q.size() && std::isspace(static_cast<unsigned char>(q[pos]))) ++pos;
        const size_t begin = pos;
        while (pos < q.size() && !std::isspace(static_cast<unsigned char>(q[pos]))) ++pos;
        if (pos == begin) break;
        const std::string token = q.substr(begin, pos - begin);
        const int ls = TokenScore(l, token), ds = TokenScore(d, token), as = TokenScore(a, token);
        const int score = std::max({ ls, ds < 0 ? -1 : ds / 2, as < 0 ? -1 : as / 3 });
        if (score < 0) return -1;
        total += score;
    }
    return total;
}

} // namespace CommandSearch
