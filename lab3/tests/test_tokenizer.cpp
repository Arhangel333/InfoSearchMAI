#include "test_framework.h"
#include "../tokenizer.h"



TEST(tokenizer_empty) {
    auto tokens = tokenize("");
    ASSERT_EQ(tokens.size(), 0u);
    return true;
}

TEST(tokenizer_single_word) {
    auto tokens = tokenize("привет");
    ASSERT_EQ(tokens.size(), 1u);
    ASSERT_EQ(tokens[0].text, "привет");
    ASSERT_EQ(tokens[0].position, 0u);
    return true;
}

TEST(tokenizer_multiple_words) {
    auto tokens = tokenize("мама мыла раму");
    ASSERT_EQ(tokens.size(), 3u);
    ASSERT_EQ(tokens[0].text, "мама");
    ASSERT_EQ(tokens[1].text, "мыла");
    ASSERT_EQ(tokens[2].text, "раму");
    return true;
}

TEST(tokenizer_positions) {
    auto tokens = tokenize("мама мыла раму");
    ASSERT_EQ(tokens[0].position, 0u);   
    ASSERT_EQ(tokens[1].position, 5u);   
    ASSERT_EQ(tokens[2].position, 10u);  
    return true;
}

TEST(tokenizer_multiple_spaces) {
    auto tokens = tokenize("мама   мыла    раму");
    ASSERT_EQ(tokens.size(), 3u);
    return true;
}



TEST(tokenizer_lowercase_default) {
    auto tokens = tokenize("МАМА МЫЛА РАМУ");
    ASSERT_EQ(tokens.size(), 3u);
    ASSERT_EQ(tokens[0].text, "мама");
    ASSERT_EQ(tokens[1].text, "мыла");
    ASSERT_EQ(tokens[2].text, "раму");
    return true;
}

TEST(tokenizer_lowercase_disabled) {
    TokenizerConfig cfg;
    cfg.lowercase = false;
    auto tokens = tokenize("Мама Мыла", cfg);
    ASSERT_EQ(tokens[0].text, "Мама");
    ASSERT_EQ(tokens[1].text, "Мыла");
    return true;
}



TEST(tokenizer_min_length_default) {
    auto tokens = tokenize("я иду в дом");
    
    ASSERT_EQ(tokens.size(), 4u);
    return true;
}

TEST(tokenizer_min_length_filter) {
    TokenizerConfig cfg;
    cfg.min_length = 3;  
    auto tokens = tokenize("я иду в дом", cfg);
    
    ASSERT_EQ(tokens.size(), 2u);
    ASSERT_EQ(tokens[0].text, "иду");
    ASSERT_EQ(tokens[1].text, "дом");
    return true;
}



TEST(tokenizer_punctuation) {
    auto tokens = tokenize("Привет, мир!");
    ASSERT_EQ(tokens.size(), 2u);
    ASSERT_EQ(tokens[0].text, "привет");
    ASSERT_EQ(tokens[1].text, "мир");
    return true;
}

TEST(tokenizer_only_punctuation) {
    auto tokens = tokenize("!!! ,,, ...");
    ASSERT_EQ(tokens.size(), 0u);
    return true;
}



TEST(tokenizer_utf8_cyrillic) {
    auto tokens = tokenize("Привет мир");
    ASSERT_EQ(tokens.size(), 2u);
    ASSERT_EQ(tokens[0].text, "привет");
    ASSERT_EQ(tokens[1].text, "мир");
    return true;
}

TEST(tokenizer_utf8_letter_ё) {
    auto tokens = tokenize("Ёжик всё");
    ASSERT_EQ(tokens.size(), 2u);
    ASSERT_EQ(tokens[0].text, "ёжик");
    ASSERT_EQ(tokens[1].text, "всё");
    return true;
}

TEST(tokenizer_utf8_mixed) {
    auto tokens = tokenize("Hello мир");
    ASSERT_EQ(tokens.size(), 2u);
    ASSERT_EQ(tokens[0].text, "hello");
    ASSERT_EQ(tokens[1].text, "мир");
    return true;
}



TEST(tokenizer_numbers) {
    auto tokens = tokenize("В 2024 году");
    
    ASSERT_TRUE(tokens.size() >= 2u);
    return true;
}



TEST(tokenizer_hyphen_word) {
    auto tokens = tokenize("Санкт-Петербург");
    
    ASSERT_TRUE(tokens.size() >= 1u);
    return true;
}



TEST(utf8_length_ascii) {
    ASSERT_EQ(utf8_length("hello"), 5u);
    return true;
}

TEST(utf8_length_cyrillic) {
    ASSERT_EQ(utf8_length("привет"), 6u);
    return true;
}

TEST(utf8_length_mixed) {
    ASSERT_EQ(utf8_length("Hello мир"), 9u);
    return true;
}

TEST(utf8_length_letter_ё) {
    ASSERT_EQ(utf8_length("всё"), 3u);
    return true;
}

TEST(utf8_length_empty) {
    ASSERT_EQ(utf8_length(""), 0u);
    return true;
}



TEST(stats_empty) {
    std::vector<Token> tokens;
    auto stats = compute_stats(tokens);
    ASSERT_EQ(stats.token_count, 0u);
    ASSERT_EQ(stats.avg_length, 0.0);
    return true;
}

TEST(stats_basic) {
    auto tokens = tokenize("мама мыла раму");
    auto stats = compute_stats(tokens);
    ASSERT_EQ(stats.token_count, 3u);
    
    ASSERT_TRUE(stats.avg_length > 3.9 && stats.avg_length < 4.1);
    ASSERT_EQ(stats.min_length, 4u);
    ASSERT_EQ(stats.max_length, 4u);
    return true;
}

TEST(stats_different_lengths) {
    auto tokens = tokenize("я иду в большой дом");
    auto stats = compute_stats(tokens);
    ASSERT_EQ(stats.token_count, 5u);
    ASSERT_EQ(stats.min_length, 1u);   
    ASSERT_EQ(stats.max_length, 7u);   
    return true;
}



int main(int argc, char* argv[]) {
    std::string filter = (argc > 1) ? argv[1] : "";
    return runAllTests(filter);
}