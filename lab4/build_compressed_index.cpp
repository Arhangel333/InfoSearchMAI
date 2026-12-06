// build_compressed_index.cpp
#include <mongoc/mongoc.h>
#include <bson/bson.h>
#include <cstdint>
#include <cstdio>
#include <unordered_map>
#include <vector>
#include <string>
#include <algorithm>

// VByte кодирование
int encode_vbyte(uint32_t num, uint8_t* out) {
    int written = 0;
    while (true) {
        uint8_t byte = num & 0x7F;
        num >>= 7;
        if (num == 0) {
            out[written++] = byte | 0x80;
            break;
        }
        out[written++] = byte;
    }
    return written;
}

// Сжатие posting list: Gap + VByte
int compress_posting(const uint32_t* in, int n, uint8_t* out) {
    uint8_t* ptr = out;
    uint32_t prev = 0;
    for (int i = 0; i < n; ++i) {
        uint32_t gap = in[i] - prev;
        ptr += encode_vbyte(gap, ptr);
        prev = in[i];
    }
    return (int)(ptr - out);
}

int main() {
    mongoc_init();
    
    mongoc_client_t* client = mongoc_client_new("mongodb://localhost:27017/");
    if (!client) {
        fprintf(stderr, "Failed to connect to MongoDB\n");
        return 1;
    }
    
    

    mongoc_database_t* db = mongoc_client_get_database(client, "crawler");
    mongoc_collection_t* src = mongoc_database_get_collection(db, "tokens_stemmed");
    mongoc_collection_t* dst = mongoc_database_get_collection(db, "tokens_compressed");

    // Удаляем старую коллекцию, если она существует
    //mongoc_collection_drop(dst, NULL);
    bson_error_t error;
    if (!mongoc_collection_drop(dst, &error)) {
        fprintf(stderr, "Drop failed: %s\n", error.message);
    }
    // Создаём заново
    dst = mongoc_database_get_collection(db, "tokens_compressed");


    bson_t* count_filter = bson_new();
    int64_t src_count = mongoc_collection_count_documents(
        src, count_filter, NULL, NULL, NULL, NULL
    );
    bson_destroy(count_filter);
    
    printf("Documents in tokens_stemmed: %ld\n", src_count);
    
    if (src_count == 0) {
        printf("Collection is empty!\n");
        mongoc_collection_destroy(src);
        mongoc_collection_destroy(dst);
        mongoc_database_destroy(db);
        mongoc_client_destroy(client);
        mongoc_cleanup();
        return 0;
    }
    
    // Хеш-таблица: stem → список doc_id
    std::unordered_map<std::string, std::vector<uint32_t>> inverted_index;
    
    // Читаем все документы
    bson_t* filter = bson_new();
    mongoc_cursor_t* cursor = mongoc_collection_find_with_opts(src, filter, NULL, NULL);
    const bson_t* doc;
    
    int processed = 0;
    
    while (mongoc_cursor_next(cursor, &doc)) {
        bson_iter_t iter;
        
        uint32_t doc_id = 0;
        if (bson_iter_init_find(&iter, doc, "doc_id")) {
            if (BSON_ITER_HOLDS_INT32(&iter)) {
                doc_id = bson_iter_int32(&iter);
            } else if (BSON_ITER_HOLDS_INT64(&iter)) {
                doc_id = (uint32_t)bson_iter_int64(&iter);
            }
        }
        if (doc_id == 0) continue;
        
        if (!bson_iter_init_find(&iter, doc, "stems") || 
            !BSON_ITER_HOLDS_ARRAY(&iter)) {
            continue;
        }
        
        bson_iter_t child_iter;
        if (!bson_iter_recurse(&iter, &child_iter)) {
            continue;
        }
        
        while (bson_iter_next(&child_iter)) {
            if (BSON_ITER_HOLDS_UTF8(&child_iter)) {
                const char* stem = bson_iter_utf8(&child_iter, NULL);
                if (stem) {
                    inverted_index[stem].push_back(doc_id);
                }
            }
        }
        
        processed++;
        if (processed % 10000 == 0) {
            printf("Processed %d documents...\n", processed);
        }
    }
    
    mongoc_cursor_destroy(cursor);
    bson_destroy(filter);
    
    printf("\n=== Building Compressed Index ===\n");
    printf("Unique stems: %zu\n", inverted_index.size());
    
    // Сортируем doc_ids и записываем сжатые posting lists
    int written = 0;
    int64_t total_original = 0;
    int64_t total_compressed = 0;
    
    for (auto& pair : inverted_index) {
        const std::string& stem = pair.first;
        std::vector<uint32_t>& doc_ids = pair.second;
        
        // Сортируем doc_ids для Gap encoding
        std::sort(doc_ids.begin(), doc_ids.end());
        
        // Удаляем дубликаты
        doc_ids.erase(std::unique(doc_ids.begin(), doc_ids.end()), doc_ids.end());
        
        int original_size = doc_ids.size() * sizeof(uint32_t);
        
        // Сжимаем
        std::vector<uint8_t> buffer(doc_ids.size() * 5);
        int compressed_size = compress_posting(doc_ids.data(), doc_ids.size(), buffer.data());
        
        // Создаем документ
        bson_t* new_doc = bson_new();
        BSON_APPEND_UTF8(new_doc, "stem", stem.c_str());
        BSON_APPEND_INT32(new_doc, "df", doc_ids.size());
        BSON_APPEND_BINARY(new_doc, "compressed", BSON_SUBTYPE_BINARY, 
                          buffer.data(), compressed_size);
        BSON_APPEND_INT32(new_doc, "original_size", original_size);
        BSON_APPEND_INT32(new_doc, "compressed_size", compressed_size);
        
        bson_error_t error;
        if (!mongoc_collection_insert_one(dst, new_doc, NULL, NULL, &error)) {
            fprintf(stderr, "Insert failed for stem '%s': %s\n", stem.c_str(), error.message);
        }
        
        bson_destroy(new_doc);
        
        total_original += original_size;
        total_compressed += compressed_size;
        written++;
        
        if (written % 10000 == 0) {
            printf("Written %d stems...\n", written);
        }
    }
    
    printf("\n=== Compression Statistics ===\n");
    printf("Total stems: %d\n", written);
    printf("Original size: %ld bytes (%.2f MB)\n", 
           total_original, total_original / 1024.0 / 1024.0);
    printf("Compressed size: %ld bytes (%.2f MB)\n", 
           total_compressed, total_compressed / 1024.0 / 1024.0);
    if (total_compressed > 0) {
        printf("Compression ratio: %.2fx\n", 
               (double)total_original / total_compressed);
    }
    
    mongoc_collection_destroy(src);
    mongoc_collection_destroy(dst);
    mongoc_database_destroy(db);
    mongoc_client_destroy(client);
    mongoc_cleanup();
    
    return 0;
}