// stem_index.cpp
// Читает документы из crawler.documents, токенизирует, стеммит,
// пишет результат в crawler.tokens_stemmed.
//
// Сборка:
//   cmake --build . --target stem_index

#include "tokenizer.h"
#include "stemmer.h"

#include <iostream>
#include <string>
#include <vector>
#include <cstdint>

#include <mongocxx/client.hpp>
#include <mongocxx/instance.hpp>
#include <mongocxx/uri.hpp>
#include <mongocxx/collection.hpp>
#include <mongocxx/exception/exception.hpp>
#include <mongocxx/options/find.hpp>

#include <bsoncxx/builder/stream/document.hpp>
#include <bsoncxx/types.hpp>

using bsoncxx::builder::stream::document;
using bsoncxx::builder::stream::open_document;
using bsoncxx::builder::stream::close_document;
using bsoncxx::builder::stream::open_array;
using bsoncxx::builder::stream::close_array;
using bsoncxx::builder::stream::finalize;

int main() {
    mongocxx::instance instance{};

    try {
        mongocxx::client client{mongocxx::uri{"mongodb://localhost:27017/"}};
        auto db = client["crawler"];
        auto docs = db["documents"];

        // Пересоздаём коллекцию tokens_stemmed
        try {
            db["tokens_stemmed"].drop();
            std::cout << "[info] старая коллекция tokens_stemmed удалена\n";
        } catch (const mongocxx::exception&) {}
        db.create_collection("tokens_stemmed");
        auto stemmed_col = db["tokens_stemmed"];
        stemmed_col.create_index(document{} << "doc_id" << 1 << finalize);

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

        for (auto&& doc : cursor) {
            // doc_id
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

            // Токенизация
            std::vector<Token> tokens = tokenize(text, cfg);

            // Стемминг: заменяем каждый токен на его стем
            std::vector<std::string> stems;
            stems.reserve(tokens.size());
            for (const auto& t : tokens) {
                stems.push_back(stem_token(t.text));
            }

            total_tokens += tokens.size();

            // Запись в tokens_stemmed
            auto builder = document{};
            builder << "doc_id" << doc_id;
            {
                auto arr = builder << "stems" << open_array;
                for (const auto& s : stems) arr << s;
                arr << close_array;
            }
            {
                auto arr = builder << "positions" << open_array;
                for (const auto& t : tokens) arr << (std::int64_t)t.position;
                arr << close_array;
            }
            builder << "token_count" << (std::int64_t)tokens.size();
            auto record = builder << finalize;

            stemmed_col.insert_one(record.view());

            ++processed;
            if (processed % 10000 == 0) {
                std::cout << "[progress] обработано документов: " << processed
                          << ", токенов: " << total_tokens << "\n";
            }
        }

        std::cout << "\n=== Готово ===\n";
        std::cout << "Обработано документов: " << processed << "\n";
        std::cout << "Всего токенов:         " << total_tokens << "\n";

    } catch (const mongocxx::exception& e) {
        std::cerr << "MongoDB error: " << e.what() << "\n";
        return 1;
    }
    return 0;
}