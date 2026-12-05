#include <mongoc/mongoc.h>
#include <bson/bson.h>
#include <cstdint>
#include <cstdio>
#include <iostream>
#include <string>
#include <sstream>
#include <vector>
#include <unordered_map>
#include <algorithm>
#include <cmath>

// === Декомпрессия VByte и Gap ===
int decode_vbyte(const uint8_t* in, uint32_t* out) {
    uint32_t result = 0; int shift = 0, read = 0;
    while (true) {
        uint8_t byte = in[read++];
        result |= (uint32_t)(byte & 0x7F) << shift;
        if (byte & 0x80) break;
        shift += 7;
    }
    *out = result;
    return read;
}

int decompress_gaps(const uint8_t* in, int size, uint32_t* out) {
    const uint8_t* end = in + size;
    uint32_t cur = 0; int cnt = 0;
    while (in < end) {
        uint32_t gap; in += decode_vbyte(in, &gap);
        cur += gap; out[cnt++] = cur;
    }
    return cnt;
}

int decompress_tfs(const uint8_t* in, int size, uint32_t* out) {
    const uint8_t* end = in + size;
    int cnt = 0;
    while (in < end) { in += decode_vbyte(in, &out[cnt++]); }
    return cnt;
}

// Вспомогательная функция для поиска одного документа по фильтру
const bson_t* find_one(mongoc_collection_t* coll, const bson_t* filter) {
    // Ограничиваем выборку одним документом
    bson_t* opts = BCON_NEW("limit", BCON_INT32(1));
    mongoc_cursor_t* cursor = mongoc_collection_find_with_opts(coll, filter, opts, NULL);
    const bson_t* result = nullptr;
    if (mongoc_cursor_next(cursor, &result)) {
        // Копируем документ, т.к. курсор может быть уничтожен
        bson_t* copy = bson_copy(result);
        bson_destroy(opts);
        mongoc_cursor_destroy(cursor);
        return copy;
    }
    bson_destroy(opts);
    mongoc_cursor_destroy(cursor);
    return nullptr;
}

int main() {
    mongoc_init();
    mongoc_client_t* client = mongoc_client_new("mongodb://localhost:27017/");
    mongoc_database_t* db = mongoc_client_get_database(client, "crawler");
    
    mongoc_collection_t* tf_coll = mongoc_database_get_collection(db, "tf_index");
    mongoc_collection_t* docs_coll = mongoc_database_get_collection(db, "documents");
    mongoc_collection_t* src_coll = mongoc_database_get_collection(db, "tokens_stemmed");

    // Считаем N (общее число документов)
    bson_t* count_filter = bson_new();
    int64_t N = mongoc_collection_count_documents(src_coll, count_filter, NULL, NULL, NULL, NULL);
    bson_destroy(count_filter);
    printf("Total documents in corpus (N): %ld\n", N);
    printf("Enter search query (stems separated by space). Type 'exit' to quit.\n> ");

    std::string line;
    while (std::getline(std::cin, line)) {
        if (line == "exit" || line == "q") break;
        if (line.empty()) { printf("> "); continue; }

        std::istringstream iss(line);
        std::string word;
        std::vector<std::string> query_stems;
        while (iss >> word) query_stems.push_back(word);

        std::unordered_map<uint32_t, double> scores;

        for (const auto& stem : query_stems) {
            bson_t* q = BCON_NEW("stem", BCON_UTF8(stem.c_str()));
            const bson_t* res = find_one(tf_coll, q);
            bson_destroy(q);

            if (!res) {
                printf("  [!] Stem '%s' not found in index.\n", stem.c_str());
                continue;
            }

            bson_iter_t iter;
            uint32_t df = 0;
            if (bson_iter_init_find(&iter, res, "df")) df = bson_iter_int32(&iter);
            if (df == 0) { bson_destroy((bson_t*)res); continue; }

            double idf = log((double)N / df);

            const uint8_t* ids_data = nullptr; uint32_t ids_len = 0;
            if (bson_iter_init_find(&iter, res, "doc_ids")) {
                bson_subtype_t subtype;
                bson_iter_binary(&iter, &subtype, &ids_len, &ids_data);
            }

            const uint8_t* tfs_data = nullptr; uint32_t tfs_len = 0;
            if (bson_iter_init_find(&iter, res, "tfs")) {
                bson_subtype_t subtype;
                bson_iter_binary(&iter, &subtype, &tfs_len, &tfs_data);
            }

            if (ids_data && tfs_data) {
                std::vector<uint32_t> doc_ids(ids_len * 5);
                std::vector<uint32_t> tfs(tfs_len * 5);
                int n_ids = decompress_gaps(ids_data, ids_len, doc_ids.data());
                int n_tfs = decompress_tfs(tfs_data, tfs_len, tfs.data());

                for (int i = 0; i < n_ids; ++i) {
                    scores[doc_ids[i]] += (double)tfs[i] * idf;
                }
            }
            bson_destroy((bson_t*)res);
        }

        // Сортировка по убыванию score
        std::vector<std::pair<uint32_t, double>> sorted_scores(scores.begin(), scores.end());
        std::sort(sorted_scores.begin(), sorted_scores.end(),
            [](const auto& a, const auto& b) { return a.second > b.second; });

        int top_k = std::min((size_t)10, sorted_scores.size());
        printf("\nTop-%d results:\n", top_k);
        
        int count = 0;
        for (const auto& p : sorted_scores) {
            if (count >= 10) break;
            
            // Пытаемся достать URL из коллекции documents
            bson_t* doc_query = BCON_NEW("doc_id", BCON_INT32((int32_t)p.first));
            const bson_t* doc_res = find_one(docs_coll, doc_query);
            bson_destroy(doc_query);
            
            const char* url = "N/A";
            if (doc_res) {
                bson_iter_t doc_iter;
                if (bson_iter_init_find(&doc_iter, doc_res, "url") && BSON_ITER_HOLDS_UTF8(&doc_iter)) {
                    url = bson_iter_utf8(&doc_iter, NULL);
                }
                bson_destroy((bson_t*)doc_res);
            }

            printf("  %d. [Score: %.4f] doc_id: %u | %s\n", ++count, p.second, p.first, url);
        }
        printf("\n> ");
    }

    mongoc_collection_destroy(src_coll);
    mongoc_collection_destroy(docs_coll);
    mongoc_collection_destroy(tf_coll);
    mongoc_database_destroy(db);
    mongoc_client_destroy(client);
    mongoc_cleanup();
    return 0;
}