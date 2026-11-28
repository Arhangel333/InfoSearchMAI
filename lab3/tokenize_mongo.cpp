// tokenize_mongo.cpp
// Читает документы из crawler.documents (с полем text), токенизирует,
// пишет результат в crawler.tokens, выводит статистику по корпусу.
//
// Сборка:
//   g++ -O2 -std=c++17 -Wall -Wextra \
//       tokenize_mongo.cpp tokenizer.cpp -I. \
//       $(pkg-config --cflags --libs libmongocxx libbsoncxx) \
//       -o tokenize_mongo

#include "tokenizer.h"

#include <iostream>
#include <string>
#include <vector>
#include <cstdint>
#include <ctime>

#include <mongocxx/client.hpp>
#include <mongocxx/instance.hpp>
#include <mongocxx/uri.hpp>
#include <mongocxx/collection.hpp>
#include <mongocxx/exception/exception.hpp>
#include <mongocxx/options/find.hpp>

#include <bsoncxx/builder/stream/document.hpp>
#include <bsoncxx/builder/stream/helpers.hpp>
#include <bsoncxx/types.hpp>
#include <bsoncxx/json.hpp>

using bsoncxx::builder::stream::document;
using bsoncxx::builder::stream::open_document;
using bsoncxx::builder::stream::close_document;
using bsoncxx::builder::stream::open_array;
using bsoncxx::builder::stream::close_array;
using bsoncxx::builder::stream::finalize;

static double now_seconds() {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (double)ts.tv_sec + (double)ts.tv_nsec * 1e-9;
}

int main() {
    mongocxx::instance instance{};

    try {
        mongocxx::client client{mongocxx::uri{"mongodb://localhost:27017/"}};
        auto db = client["crawler"];

        auto docs = db["documents"];

        // Пересоздаём tokens
        try {
            db["tokens"].drop();
            std::cout << "[info] старая коллекция tokens удалена\n";
        } catch (const mongocxx::exception&) {}
        db.create_collection("tokens");
        auto tokens_col = db["tokens"];
        tokens_col.create_index(document{} << "doc_id" << 1 << finalize);

        // Фильтр: text существует и непустой
        auto filter = document{}
            << "text" << open_document
                << "$exists" << true
                << "$ne" << ""
            << close_document
            << finalize;

        mongocxx::options::find opts;
        opts.sort(document{} << "doc_id" << 1 << finalize);
        opts.projection(document{}
            << "doc_id" << 1
            << "text"   << 1
            << "_id"    << 0
            << finalize);

        auto cursor = docs.find(filter.view(), opts);

        TokenizerConfig cfg;

        std::uint64_t processed = 0;
        std::uint64_t total_tokens = 0;
        std::uint64_t sum_lengths = 0;   // сумма длин токенов в UTF-8 символах
        std::uint64_t sum_bytes = 0;     // сумма байтов текстов (для КБ/с)

        double t0 = now_seconds();

        for (auto&& doc : cursor) {
            std::int64_t doc_id = 0;
            auto id_el = doc["doc_id"];
            if (id_el) {
                switch (id_el.type()) {
                    case bsoncxx::type::k_int32:
                        doc_id = id_el.get_int32().value;
                        break;
                    case bsoncxx::type::k_int64:
                        doc_id = id_el.get_int64().value;
                        break;
                    case bsoncxx::type::k_double:
                        doc_id = (std::int64_t)id_el.get_double().value;
                        break;
                    default:
                        continue;
                }
            } else {
                continue;
            }

            auto text_el = doc["text"];
            if (!text_el || text_el.type() != bsoncxx::type::k_string) continue;
            std::string text{text_el.get_string().value};

            std::vector<Token> tokens = tokenize(text, cfg);

            // Накопление статистики по корпусу
            sum_bytes += (std::uint64_t)text.size();
            for (const auto& t : tokens) {
                sum_lengths += (std::uint64_t)utf8_length(t.text);
            }
            total_tokens += tokens.size();

            // Запись
            auto builder = document{};
            builder << "doc_id" << doc_id;
            {
                auto arr = builder << "tokens" << open_array;
                for (const auto& t : tokens) arr << t.text;
                arr << close_array;
            }
            {
                auto arr = builder << "positions" << open_array;
                for (const auto& t : tokens) arr << (std::int64_t)t.position;
                arr << close_array;
            }
            builder << "token_count" << (std::int64_t)tokens.size();
            auto record = builder << finalize;

            tokens_col.insert_one(record.view());

            ++processed;
            if (processed % 10000 == 0) {
                std::cout << "[progress] обработано документов: " << processed
                          << ", токенов: " << total_tokens << "\n";
            }
        }

        double t1 = now_seconds();
        double elapsed = t1 - t0;

        // Финальная статистика
        double avg_token_len = (total_tokens > 0)
            ? (double)sum_lengths / (double)total_tokens
            : 0.0;
        double kb = (double)sum_bytes / 1024.0;
        double mb = (double)sum_bytes / (1024.0 * 1024.0);

        std::cout << "\n=== Готово ===\n";
        std::cout << "Обработано документов: " << processed << "\n";
        std::cout << "Всего токенов:         " << total_tokens << "\n";
        std::cout << "Сумма длин токенов:    " << sum_lengths << " (UTF-8 chars)\n";
        std::cout << "Средняя длина токена:  " << avg_token_len << " (UTF-8 chars)\n";
        std::cout << "Суммарный объём текстов: " << sum_bytes << " байт ("
                  << mb << " МБ)\n";
        std::cout << "Время выполнения:      " << elapsed << " с\n";
        if (elapsed > 0.0) {
            std::cout << "Скорость:              " << (kb / elapsed) << " КБ/с ("
                      << (mb / elapsed) << " МБ/с)\n";
            std::cout << "Токенов/с:             "
                      << (double)total_tokens / elapsed << "\n";
            std::cout << "Документов/с:          "
                      << (double)processed / elapsed << "\n";
        }

    } catch (const mongocxx::exception& e) {
        std::cerr << "MongoDB error: " << e.what() << "\n";
        return 1;
    }

    return 0;
}