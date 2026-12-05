#include "test_framework.h"
#include "../stemmer.h"

// ===== Базовые тесты =====

TEST(stemmer_empty) {
    ASSERT_EQ(stem_token(""), "");
    return true;
}

TEST(stemmer_short_word) {
    // Короткие слова не должны ломаться
    std::string result = stem_token("я");
    ASSERT_TRUE(result.size() >= 1);
    return true;
}

TEST(stemmer_same_word) {
    // Одно и то же слово — один и тот же стем
    ASSERT_EQ(stem_token("мама"), stem_token("мама"));
    return true;
}

// ===== Словоформы "мама" =====

TEST(stemmer_mama_nominative) {
    std::string base = stem_token("мама");
    std::string gen = stem_token("мамы");
    ASSERT_EQ(base, gen);
    return true;
}

TEST(stemmer_mama_dative) {
    std::string base = stem_token("мама");
    std::string dat = stem_token("маме");
    ASSERT_EQ(base, dat);
    return true;
}

TEST(stemmer_mama_accusative) {
    std::string base = stem_token("мама");
    std::string acc = stem_token("маму");
    ASSERT_EQ(base, acc);
    return true;
}

TEST(stemmer_mama_instrumental) {
    std::string base = stem_token("мама");
    std::string inst = stem_token("мамой");
    ASSERT_EQ(base, inst);
    return true;
}

TEST(stemmer_mama_plural) {
    std::string base = stem_token("мама");
    std::string pl = stem_token("мамы");
    ASSERT_EQ(base, pl);
    return true;
}

// ===== Словоформы "дом" =====

TEST(stemmer_dom_all_forms) {
    std::string base = stem_token("дом");
    ASSERT_EQ(stem_token("дома"), base);
    ASSERT_EQ(stem_token("дому"), base);
    ASSERT_EQ(stem_token("домом"), base);
    ASSERT_EQ(stem_token("доме"), base);
    return true;
}

TEST(stemmer_dom_plural) {
    std::string base = stem_token("дом");
    ASSERT_EQ(stem_token("дома"), base);
    ASSERT_EQ(stem_token("домов"), base);
    ASSERT_EQ(stem_token("домам"), base);
    ASSERT_EQ(stem_token("домах"), base);
    return true;
}

// ===== Глаголы =====

TEST(stemmer_verb_read) {
    std::string base = stem_token("читать");
    std::string past = stem_token("читал");
    std::string pres = stem_token("читает");
    // Все формы должны дать одну основу
    ASSERT_EQ(base, past);
    ASSERT_EQ(base, pres);
    return true;
}

TEST(stemmer_verb_run) {
    std::string base = stem_token("бежать");
    std::string past = stem_token("бежал");
    std::string fem = stem_token("бежала");
    ASSERT_EQ(base, past);
    ASSERT_EQ(base, fem);
    return true;
}

// ===== Прилагательные =====

TEST(stemmer_adj_beautiful) {
    std::string masc = stem_token("красивый");
    std::string fem = stem_token("красивая");
    std::string neu = stem_token("красивое");
    std::string pl = stem_token("красивые");
    ASSERT_EQ(masc, fem);
    ASSERT_EQ(masc, neu);
    ASSERT_EQ(masc, pl);
    return true;
}

// ===== Разные слова должны давать разные стемы =====

TEST(stemmer_different_words) {
    std::string s1 = stem_token("мама");
    std::string s2 = stem_token("папа");
    ASSERT_NE(s1, s2);
    return true;
}

TEST(stemmer_different_roots) {
    std::string s1 = stem_token("дом");
    std::string s2 = stem_token("кот");
    ASSERT_NE(s1, s2);
    return true;
}

// ===== UTF-8 =====

TEST(stemmer_utf8_ё) {
    std::string result = stem_token("ёлка");
    ASSERT_TRUE(result.size() >= 2);
    return true;
}

TEST(stemmer_utf8_no_crash) {
    // Проверка, что не падает на разных UTF-8 символах
    std::string r1 = stem_token("Всё хорошо");
    std::string r2 = stem_token("Ёжик");
    ASSERT_TRUE(r1.size() >= 1);
    ASSERT_TRUE(r2.size() >= 1);
    return true;
}

// ===== Main =====

int main(int argc, char* argv[]) {
    std::string filter = (argc > 1) ? argv[1] : "";
    return runAllTests(filter);
}