// build_tf_index.cpp
#include <mongoc/mongoc.h>
#include <bson/bson.h>
#include <cstdint>
#include <cstdio>
#include <unordered_map>
#include <vector>
#include <string>
#include <algorithm>
#include <cmath>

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
int compress_gaps(const uint32_t* in, int n, uint8_t* out) {
    uint8_t* ptr = out;
    uint32_t prev = 0;
    for (int i = 0; i < n; ++i) {
        uint32_t gap = in[i] - prev;
        ptr += encode_vbyte(gap, ptr);
        prev = in[i];
    }
    return (int)(ptr - out);
}

// Сжатие TF (просто VByte, без Gap — TF не монотонный)
int compress_tfs(const uint32_t* in, int n, uint8_t* out) {
    uint8_t* ptr = out;
    for (int i = 0; i < n; ++i) {
        ptr += encode_vbyte(in[i], ptr);
    }
    return (int)(ptr - out);
}

int main() {
    mongoc_init();
    
    mongoc_client_t* client = mongoc_client_new("mongodb://localhost:27017/");
    mongoc_database_t* db = mongoc_client_get_database(client, "crawler");
    mongoc_collection_t* src = mongoc_database_get_collection(db, "tokens_stemmed");
    mongoc_collection_t* dst = mongoc_database_get_collection(db, "tf_index");
    
    bson_t* count_filter = bson_new();
    int64_t N = mongoc_collection_count_documents(src, count_filter, NULL, NULL, NULL, NULL);
    bson_destroy(count_filter);
    printf("Total documents N = %ld\n", N);
    
    // stem -> {doc_id -> tf}
    std::unordered_map<std::string, std::unordered_map<uint32_t, uint32_t>> index;
    
    bson_t* filter = bson_new();
    mongoc_cursor_t* cursor = mongoc_collection_find_with_opts(src, filter, NULL, NULL);
    const bson_t* doc;
    int processed = 0;
    
    while (mongoc_cursor_next(cursor, &doc)) {
        bson_iter_t iter;
        
        // doc_id
        uint32_t doc_id = 0;
        if (bson_iter_init_find(&iter, doc, "doc_id")) {
            if (BSON_ITER_HOLDS_INT32(&iter)) doc_id = bson_iter_int32(&iter);
            else if (BSON_ITER_HOLDS_INT64(&iter)) doc_id = (uint32_t)bson_iter_int64(&iter);
        }
        if (doc_id == 0) continue;
        
        // stems[]
        if (!bson_iter_init_find(&iter, doc, "stems") || !BSON_ITER_HOLDS_ARRAY(&iter)) continue;
        bson_iter_t child_iter;
        if (!bson_iter_recurse(&iter, &child_iter)) continue;
        
        while (bson_iter_next(&child_iter)) {
            if (BSON_ITER_HOLDS_UTF8(&child_iter)) {
                const char* stem = bson_iter_utf8(&child_iter, NULL);
                if (stem) index[stem][doc_id]++;
            }
        }
        
        if (++processed % 10000 == 0) printf("Processed %d documents...\n", processed);
    }
    mongoc_cursor_destroy(cursor);
    bson_destroy(filter);
    
    printf("Unique stems: %zu\n", index.size());
    
    // Записываем в tf_index
    int written = 0;
    int64_t total_original = 0, total_compressed = 0;
    
    for (auto& pair : index) {
        const std::string& stem = pair.first;
        auto& doc_tf_map = pair.second;
        
        // Сортируем по doc_id
        std::vector<std::pair<uint32_t, uint32_t>> postings(doc_tf_map.begin(), doc_tf_map.end());
        std::sort(postings.begin(), postings.end());
        
        std::vector<uint32_t> doc_ids, tfs;
        doc_ids.reserve(postings.size());
        tfs.reserve(postings.size());
        for (const auto& p : postings) {
            doc_ids.push_back(p.first);
            tfs.push_back(p.second);
        }
        
        uint32_t df = doc_ids.size();
        int orig_doc_ids_size = df * sizeof(uint32_t);
        int orig_tfs_size = df * sizeof(uint32_t);
        int original_size = orig_doc_ids_size + orig_tfs_size;
        
        std::vector<uint8_t> buf_ids(df * 5), buf_tfs(df * 5);
        int comp_ids_size = compress_gaps(doc_ids.data(), df, buf_ids.data());
        int comp_tfs_size = compress_tfs(tfs.data(), df, buf_tfs.data());
        int compressed_size = comp_ids_size + comp_tfs_size;
        
        bson_t* new_doc = bson_new();
        BSON_APPEND_UTF8(new_doc, "stem", stem.c_str());
        BSON_APPEND_INT32(new_doc, "df", df);
        BSON_APPEND_BINARY(new_doc, "doc_ids", BSON_SUBTYPE_BINARY, buf_ids.data(), comp_ids_size);
        BSON_APPEND_BINARY(new_doc, "tfs", BSON_SUBTYPE_BINARY, buf_tfs.data(), comp_tfs_size);
        BSON_APPEND_INT32(new_doc, "original_size", original_size);
        BSON_APPEND_INT32(new_doc, "compressed_size", compressed_size);
        
        bson_error_t error;
        if (!mongoc_collection_insert_one(dst, new_doc, NULL, NULL, &error)) {
            fprintf(stderr, "Insert failed: %s\n", error.message);
        }
        bson_destroy(new_doc);
        
        total_original += original_size;
        total_compressed += compressed_size;
        if (++written % 10000 == 0) printf("Written %d stems...\n", written);
    }
    
    printf("\n=== TF-IDF Index Statistics ===\n");
    printf("Stems: %d\n", written);
    printf("Original size: %.2f MB\n", total_original / 1024.0 / 1024.0);
    printf("Compressed size: %.2f MB\n", total_compressed / 1024.0 / 1024.0);
    printf("Compression ratio: %.2fx\n", (double)total_original / total_compressed);
    printf("N (total docs): %ld\n", N);
    
    mongoc_collection_destroy(src);
    mongoc_collection_destroy(dst);
    mongoc_database_destroy(db);
    mongoc_client_destroy(client);
    mongoc_cleanup();
    return 0;
}