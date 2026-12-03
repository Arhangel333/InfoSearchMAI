// boolean_search.cpp
// Булев поиск по инвертированному индексу (коллекция crawler.tokens_stemmed).
// Поддерживает AND, OR, NOT, скобки. Термы стеммятся через stem_token.
//
// Примеры:
//   ./boolean_search "хоккей AND матч"
//   ./boolean_search "хоккей OR футбол"
//   ./boolean_search "спорт AND NOT футбол"
//   ./boolean_search "(хоккей OR футбол) AND матч"
//
// Сборка: cmake --build . --target boolean_search

#include "tokenizer.h"
#include "stemmer.h"

#include <iostream>
#include <string>
#include <vector>
#include <cstdint>
#include <cstring>
#include <cctype>

#include <mongocxx/client.hpp>
#include <mongocxx/instance.hpp>
#include <mongocxx/uri.hpp>
#include <mongocxx/collection.hpp>
#include <mongocxx/exception/exception.hpp>
#include <mongocxx/options/find.hpp>

#include <bsoncxx/builder/stream/document.hpp>
#include <bsoncxx/types.hpp>

using bsoncxx::builder::stream::document;
using bsoncxx::builder::stream::finalize;

// ============================================================
// Глобальные: клиент и коллекция (инициализируются в main)
// ============================================================
static mongocxx::client* g_client = nullptr;
static mongocxx::collection* g_col = nullptr;

// ============================================================
// Поиск posting list по стему
// ============================================================

static std::vector<int64_t> get_postings(const std::string& stem) {
    std::vector<int64_t> ids;
    auto filter = document{} << "stems" << stem << finalize;
    mongocxx::options::find opts;
    opts.projection(document{} << "doc_id" << 1 << "_id" << 0 << finalize);
    opts.sort(document{} << "doc_id" << 1 << finalize);

    auto cursor = g_col->find(filter.view(), opts);
    for (auto&& d : cursor) {
        auto el = d["doc_id"];
        if (!el) continue;
        if (el.type() == bsoncxx::type::k_int32) {
            ids.push_back((int64_t)el.get_int32().value);
        } else if (el.type() == bsoncxx::type::k_int64) {
            ids.push_back((int64_t)el.get_int64().value);
        } else if (el.type() == bsoncxx::type::k_double) {
            ids.push_back((int64_t)el.get_double().value);
        }
    }
    return ids;
}

// Получить ВСЕ doc_id (для NOT)
static std::vector<int64_t> get_all_doc_ids() {
    std::vector<int64_t> ids;
    auto filter = document{} << finalize;
    mongocxx::options::find opts;
    opts.projection(document{} << "doc_id" << 1 << "_id" << 0 << finalize);
    opts.sort(document{} << "doc_id" << 1 << finalize);
    auto cursor = g_col->find(filter.view(), opts);
    for (auto&& d : cursor) {
        auto el = d["doc_id"];
        if (!el) continue;
        if (el.type() == bsoncxx::type::k_int32)
            ids.push_back((int64_t)el.get_int32().value);
        else if (el.type() == bsoncxx::type::k_int64)
            ids.push_back((int64_t)el.get_int64().value);
        else if (el.type() == bsoncxx::type::k_double)
            ids.push_back((int64_t)el.get_double().value);
    }
    return ids;
}

// ============================================================
// Операции над множествами doc_id (списки отсортированы)
// ============================================================

static std::vector<int64_t> op_and(const std::vector<int64_t>& a,
                                    const std::vector<int64_t>& b) {
    std::vector<int64_t> r;
    r.reserve(a.size() < b.size() ? a.size() : b.size());
    size_t i = 0, j = 0;
    while (i < a.size() && j < b.size()) {
        if (a[i] == b[j]) { r.push_back(a[i]); ++i; ++j; }
        else if (a[i] < b[j]) ++i;
        else ++j;
    }
    return r;
}

static std::vector<int64_t> op_or(const std::vector<int64_t>& a,
                                   const std::vector<int64_t>& b) {
    std::vector<int64_t> r;
    r.reserve(a.size() + b.size());
    size_t i = 0, j = 0;
    while (i < a.size() && j < b.size()) {
        if (a[i] == b[j]) { r.push_back(a[i]); ++i; ++j; }
        else if (a[i] < b[j]) r.push_back(a[i++]);
        else r.push_back(b[j++]);
    }
    while (i < a.size()) r.push_back(a[i++]);
    while (j < b.size()) r.push_back(b[j++]);
    return r;
}

static std::vector<int64_t> op_not(const std::vector<int64_t>& a) {
    // Все doc_id минус a
    std::vector<int64_t> all = get_all_doc_ids();
    std::vector<int64_t> r;
    r.reserve(all.size());
    size_t i = 0, j = 0;
    while (i < all.size()) {
        if (j < a.size() && all[i] == a[j]) { ++i; ++j; }
        else { r.push_back(all[i]); ++i; }
    }
    return r;
}

// ============================================================
// Парсер: рекурсивный спуск
//   expr   := term (('AND'|'OR') term)*
//   term   := 'NOT' term | '(' expr ')' | WORD
// Приоритет: NOT > AND > OR
// ============================================================

struct Parser {
    std::vector<std::string> tokens;
    size_t pos;
    std::vector<int64_t> all_ids;  // для NOT
    bool have_all;
    std::string error;

    Parser(const std::vector<std::string>& t) : tokens(t), pos(0), have_all(false) {}

    bool at_end() const { return pos >= tokens.size(); }
    const std::string& peek() const { return tokens[pos]; }
    bool accept(const char* s) {
        if (!at_end() && tokens[pos] == s) { ++pos; return true; }
        return false;
    }

    // Получить posting list для терма: токенизация + стемминг
    std::vector<int64_t> get_term_postings(const std::string& word) {
        TokenizerConfig cfg;
        std::vector<Token> toks = tokenize(word, cfg);
        std::vector<int64_t> result;
        bool first = true;
        for (size_t k = 0; k < toks.size(); ++k) {
            std::string stem = stem_token(toks[k].text);
            std::vector<int64_t> p = get_postings(stem);
            if (first) { result = std::move(p); first = false; }
            else { result = op_and(result, p); }  // "машинное обучение" -> AND
        }
        return result;
    }

    // expr := term (('AND'|'OR') term)*  — с учётом приоритета AND > OR
    // Реализуем: or_expr := and_expr ('OR' and_expr)*
    //           and_expr := unary ('AND' unary)*
    //           unary := 'NOT' unary | '(' expr ')' | WORD

    std::vector<int64_t> parse() { return parse_or(); }

    std::vector<int64_t> parse_or() {
        std::vector<int64_t> left = parse_and();
        while (accept("OR")) {
            std::vector<int64_t> right = parse_and();
            left = op_or(left, right);
        }
        return left;
    }

    std::vector<int64_t> parse_and() {
        std::vector<int64_t> left = parse_unary();
        while (accept("AND")) {
            std::vector<int64_t> right = parse_unary();
            left = op_and(left, right);
        }
        return left;
    }

    std::vector<int64_t> parse_unary() {
        if (accept("NOT")) {
            std::vector<int64_t> a = parse_unary();
            return op_not(a);
        }
        if (accept("(")) {
            std::vector<int64_t> e = parse_or();
            if (!accept(")")) error = "expected ')'";
            return e;
        }
        if (at_end()) { error = "unexpected end"; return {}; }
        std::string word = tokens[pos++];
        return get_term_postings(word);
    }
};

// ============================================================
// Лексер: разбивает строку на токены (слова, скобки, AND/OR/NOT)
// ============================================================

static std::vector<std::string> lex(const std::string& q) {
    std::vector<std::string> out;
    size_t i = 0, n = q.size();
    while (i < n) {
        unsigned char c = (unsigned char)q[i];
        if (c == ' ' || c == '\t' || c == '\n' || c == '\r') { ++i; continue; }
        if (c == '(' || c == ')') { out.push_back(std::string(1, (char)c)); ++i; continue; }

        // собрать «слово» — последовательность непробельных символов, кроме скобок
        size_t start = i;
        while (i < n) {
            unsigned char d = (unsigned char)q[i];
            if (d == ' ' || d == '\t' || d == '\n' || d == '\r' ||
                d == '(' || d == ')') break;
            ++i;
        }
        std::string w = q.substr(start, i - start);
        // Приведение к верхнему регистру для AND/OR/NOT
        std::string upper;
        upper.reserve(w.size());
        for (size_t k = 0; k < w.size(); ++k)
            upper.push_back((char)toupper((unsigned char)w[k]));
        if (upper == "AND" || upper == "OR" || upper == "NOT") {
            out.push_back(upper);
        } else {
            out.push_back(w);
        }
    }
    return out;
}

// ============================================================
// main
// ============================================================

int main(int argc, char** argv) {
    if (argc < 2) {
        std::cerr << "Usage: " << argv[0] << " \"<query>\"\n"
                  << "  Examples:\n"
                  << "    " << argv[0] << " \"хоккей AND матч\"\n"
                  << "    " << argv[0] << " \"(хоккей OR футбол) AND NOT матч\"\n";
        return 1;
    }

    std::string query;
    for (int i = 1; i < argc; ++i) {
        if (i > 1) query += ' ';
        query += argv[i];
    }

    mongocxx::instance instance{};
    try {
        mongocxx::client client{mongocxx::uri{"mongodb://localhost:27017/"}};
        auto db = client["crawler"];
        auto col = db["tokens_stemmed"];

        g_client = &client;
        g_col = &col;

        std::vector<std::string> toks = lex(query);
        if (toks.empty()) { std::cerr << "empty query\n"; return 1; }

        Parser p(toks);
        std::vector<int64_t> result = p.parse();
        if (!p.error.empty()) {
            std::cerr << "parse error: " << p.error << "\n";
            return 1;
        }

        std::cout << "Query: " << query << "\n";
        std::cout << "Found: " << result.size() << " documents\n";
        size_t show = result.size() < 50 ? result.size() : 50;
        std::cout << "doc_ids";
        if (result.size() > show) std::cout << " (first " << show << ")";
        std::cout << ": ";
        for (size_t k = 0; k < show; ++k) {
            if (k) std::cout << ", ";
            std::cout << result[k];
        }
        std::cout << "\n";

    } catch (const mongocxx::exception& e) {
        std::cerr << "MongoDB error: " << e.what() << "\n";
        return 1;
    }
    return 0;
}