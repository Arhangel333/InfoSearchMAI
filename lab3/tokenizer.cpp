// tokenizer.cpp
// Реализация токенизатора. Объявления — в tokenizer.h.
// Правила: токен = максимальная последовательность букв (кириллица + латиница)
// и/или цифр; всё остальное — разделитель. Приведение к нижнему регистру.

#include "tokenizer.h"

#include <cstring>

// ============================================================
// UTF-8 утилиты
// ============================================================

static int utf8_char_len(unsigned char lead) {
    if ((lead & 0x80) == 0x00) return 1;
    if ((lead & 0xE0) == 0xC0) return 2;
    if ((lead & 0xF0) == 0xE0) return 3;
    if ((lead & 0xF8) == 0xF0) return 4;
    return 0;
}

static int utf8_decode(const std::string& s, size_t i, unsigned int& cp) {
    unsigned char b0 = (unsigned char)s[i];
    if (b0 < 0x80) { cp = b0; return 1; }

    int len = utf8_char_len(b0);
    if (len == 0) { cp = 0xFFFD; return 1; }
    if (i + (size_t)len > s.size()) { cp = 0xFFFD; return 1; }

    if (len == 2) {
        cp = ((unsigned int)(b0 & 0x1F) << 6)
           | ((unsigned int)((unsigned char)s[i+1] & 0x3F));
    } else if (len == 3) {
        cp = ((unsigned int)(b0 & 0x0F) << 12)
           | ((unsigned int)((unsigned char)s[i+1] & 0x3F) << 6)
           | ((unsigned int)((unsigned char)s[i+2] & 0x3F));
    } else {
        cp = ((unsigned int)(b0 & 0x07) << 18)
           | ((unsigned int)((unsigned char)s[i+1] & 0x3F) << 12)
           | ((unsigned int)((unsigned char)s[i+2] & 0x3F) << 6)
           | ((unsigned int)((unsigned char)s[i+3] & 0x3F));
    }
    return len;
}

// Не static — используется из tokenize_mongo.cpp
size_t utf8_length(const std::string& s) {
    size_t i = 0, n = 0;
    while (i < s.size()) {
        int len = utf8_char_len((unsigned char)s[i]);
        if (len == 0) { ++i; ++n; continue; }
        i += (size_t)len; ++n;
    }
    return n;
}

static void utf8_encode(unsigned int cp, std::string& out) {
    if (cp < 0x80) {
        out.push_back((char)cp);
    } else if (cp < 0x800) {
        out.push_back((char)(0xC0 | (cp >> 6)));
        out.push_back((char)(0x80 | (cp & 0x3F)));
    } else if (cp < 0x10000) {
        out.push_back((char)(0xE0 | (cp >> 12)));
        out.push_back((char)(0x80 | ((cp >> 6) & 0x3F)));
        out.push_back((char)(0x80 | (cp & 0x3F)));
    } else {
        out.push_back((char)(0xF0 | (cp >> 18)));
        out.push_back((char)(0x80 | ((cp >> 12) & 0x3F)));
        out.push_back((char)(0x80 | ((cp >> 6) & 0x3F)));
        out.push_back((char)(0x80 | (cp & 0x3F)));
    }
}

// ============================================================
// Классификация символов
// ============================================================

static bool is_digit_cp(unsigned int cp) {
    return cp >= (unsigned int)'0' && cp <= (unsigned int)'9';
}

static bool is_latin_letter(unsigned int cp) {
    return (cp >= (unsigned int)'A' && cp <= (unsigned int)'Z') ||
           (cp >= (unsigned int)'a' && cp <= (unsigned int)'z');
}

static bool is_cyrillic_letter(unsigned int cp) {
    return cp >= 0x0400 && cp <= 0x04FF;
}

static bool is_letter(unsigned int cp) {
    return is_latin_letter(cp) || is_cyrillic_letter(cp);
}

static bool is_token_char(unsigned int cp) {
    return is_letter(cp) || is_digit_cp(cp);
}

static unsigned int to_lower_cp(unsigned int cp) {
    if (cp >= (unsigned int)'A' && cp <= (unsigned int)'Z') return cp + 32;
    if (cp >= 0x0410 && cp <= 0x042F) return cp + 0x20;
    if (cp == 0x0401) return 0x0451;
    return cp;
}

// ============================================================
// Основная токенизация
// ============================================================

std::vector<Token> tokenize(const std::string& input, const TokenizerConfig& cfg) {
    std::vector<Token> tokens;
    tokens.reserve(input.size() / 6);

    const size_t n = input.size();
    size_t i = 0;

    std::string cur;
    cur.reserve(32);
    size_t cur_start = 0;

    auto flush = [&]() {
        if (cur.empty()) return;
        if (utf8_length(cur) >= cfg.min_length) {
            Token t;
            t.text = std::move(cur);
            t.position = cur_start;
            tokens.push_back(std::move(t));
        }
        cur.clear();
        cur.reserve(32);
    };

    while (i < n) {
        unsigned int cp = 0;
        int clen = utf8_decode(input, i, cp);
        if (clen <= 0) { ++i; continue; }

        if (!is_token_char(cp)) {
            flush();
            i += (size_t)clen;
            continue;
        }

        if (cur.empty()) cur_start = i;

        if (cfg.lowercase) {
            utf8_encode(to_lower_cp(cp), cur);
        } else {
            cur.append(input, i, (size_t)clen);
        }
        i += (size_t)clen;
    }
    flush();
    return tokens;
}

// ============================================================
// Статистика
// ============================================================

TokenStats compute_stats(const std::vector<Token>& tokens) {
    TokenStats s;
    s.token_count = tokens.size();
    if (tokens.empty()) return s;

    size_t total = 0;
    s.min_length = (size_t)-1;
    for (size_t k = 0; k < tokens.size(); ++k) {
        size_t L = utf8_length(tokens[k].text);
        total += L;
        if (L < s.min_length) s.min_length = L;
        if (L > s.max_length) s.max_length = L;
    }
    s.avg_length = (double)total / (double)tokens.size();
    return s;
}