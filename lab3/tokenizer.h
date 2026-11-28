#ifndef TOKENIZER_H
#define TOKENIZER_H

#include <string>
#include <vector>
#include <cstddef>

struct Token {
    std::string text;
    size_t position;
};

struct TokenizerConfig {
    bool lowercase = true;
    size_t min_length = 1;
};

struct TokenStats {
    size_t token_count = 0;
    double avg_length = 0.0;
    size_t min_length = 0;
    size_t max_length = 0;
};

// Возвращает количество UTF-8 символов в строке
size_t utf8_length(const std::string& s);

std::vector<Token> tokenize(const std::string& input,
                            const TokenizerConfig& cfg = TokenizerConfig());

TokenStats compute_stats(const std::vector<Token>& tokens);

#endif // TOKENIZER_H