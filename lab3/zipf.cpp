// zipf.cpp
// Читает crawler.tokens, считает частоты термов, выгружает zipf.csv
// (rank,term,freq) для построения графика. Без STL для структур данных.
//
// Сборка:
//   g++ -O2 -std=c++17 -Wall -Wextra \
//       zipf.cpp $(pkg-config --cflags --libs libmongocxx libbsoncxx) \
//       -o zipf

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cstdint>
#include <string>          // разрешено только для чтения из BSON
#include <vector>          // разрешено только для временного буфера BSON

#include <mongocxx/client.hpp>
#include <mongocxx/instance.hpp>
#include <mongocxx/uri.hpp>
#include <mongocxx/collection.hpp>
#include <mongocxx/exception/exception.hpp>
#include <bsoncxx/builder/stream/document.hpp>
#include <bsoncxx/types.hpp>

using bsoncxx::builder::stream::document;
using bsoncxx::builder::stream::finalize;

// ============================================================
// Своя хеш-таблица: term -> freq (метод цепочек)
// ============================================================

struct Entry {
    char*  term;     // владеем строкой
    int    len;
    uint64_t freq;
    Entry* next;
};

struct HashTable {
    Entry**  buckets;
    size_t   nbuckets;
    size_t   size;        // число уникальных термов
};

static uint64_t fnv1a(const char* s, int len) {
    uint64_t h = 1469598103934665603ULL;
    for (int i = 0; i < len; ++i) {
        h ^= (unsigned char)s[i];
        h *= 1099511628211ULL;
    }
    return h;
}

static void ht_init(HashTable& ht, size_t nbuckets) {
    ht.buckets = (Entry**)calloc(nbuckets, sizeof(Entry*));
    ht.nbuckets = nbuckets;
    ht.size = 0;
}

static void ht_rehash(HashTable& ht);

static void ht_add(HashTable& ht, const char* term, int len) {
    uint64_t h = fnv1a(term, len);
    size_t idx = h % ht.nbuckets;
    for (Entry* e = ht.buckets[idx]; e; e = e->next) {
        if (e->len == len && memcmp(e->term, term, len) == 0) {
            e->freq++;
            return;
        }
    }
    Entry* e = (Entry*)malloc(sizeof(Entry));
    e->term = (char*)malloc(len);
    memcpy(e->term, term, len);
    e->len = len;
    e->freq = 1;
    e->next = ht.buckets[idx];
    ht.buckets[idx] = e;
    ht.size++;
    if (ht.size > ht.nbuckets * 7 / 10) ht_rehash(ht);
}

static void ht_rehash(HashTable& ht) {
    size_t newn = ht.nbuckets * 2;
    Entry** nb = (Entry**)calloc(newn, sizeof(Entry*));
    for (size_t i = 0; i < ht.nbuckets; ++i) {
        Entry* e = ht.buckets[i];
        while (e) {
            Entry* next = e->next;
            size_t idx = fnv1a(e->term, e->len) % newn;
            e->next = nb[idx];
            nb[idx] = e;
            e = next;
        }
    }
    free(ht.buckets);
    ht.buckets = nb;
    ht.nbuckets = newn;
}

static void ht_free(HashTable& ht) {
    for (size_t i = 0; i < ht.nbuckets; ++i) {
        Entry* e = ht.buckets[i];
        while (e) { Entry* n = e->next; free(e->term); free(e); e = n; }
    }
    free(ht.buckets);
}

// ============================================================
// Сбор всех Entry в массив для сортировки
// ============================================================

struct Pair { const char* term; int len; uint64_t freq; };

static int cmp_pair_desc(const void* a, const void* b) {
    const Pair* x = (const Pair*)a;
    const Pair* y = (const Pair*)b;
    if (x->freq > y->freq) return -1;
    if (x->freq < y->freq) return  1;
    return 0;
}

// ============================================================
// main
// ============================================================

int main(int argc, char** argv) {
    const char* out_path = (argc > 1) ? argv[1] : "zipf.csv";

    mongocxx::instance instance{};
    try {
        mongocxx::client client{mongocxx::uri{"mongodb://localhost:27017/"}};
        auto db = client["crawler"];
        auto col = db["tokens"];

        HashTable ht; ht_init(ht, 1u << 20);   // 1M бакетов стартуем

        uint64_t total_tokens = 0;

        auto cursor = col.find({});
        for (auto&& doc : cursor) {
            auto arr = doc["tokens"];
            if (!arr || arr.type() != bsoncxx::type::k_array) continue;
            for (auto&& el : arr.get_array().value) {
                if (el.type() != bsoncxx::type::k_string) continue;
                auto sv = el.get_string().value;
                ht_add(ht, sv.data(), (int)sv.size());
                total_tokens++;
            }
        }

        fprintf(stderr, "total_tokens=%llu unique_terms=%zu buckets=%zu\n",
                (unsigned long long)total_tokens, ht.size, ht.nbuckets);

        // Собрать в массив
        Pair* arr = (Pair*)malloc(sizeof(Pair) * ht.size);
        size_t k = 0;
        for (size_t i = 0; i < ht.nbuckets; ++i) {
            for (Entry* e = ht.buckets[i]; e; e = e->next) {
                arr[k++] = { e->term, e->len, e->freq };
            }
        }

        // Отсортировать по убыванию частоты
        qsort(arr, k, sizeof(Pair), cmp_pair_desc);

        // Выгрузить rank,term,freq
        FILE* f = fopen(out_path, "w");
        if (!f) { perror("fopen"); return 1; }
        fprintf(f, "rank,term,freq\n");
        for (size_t i = 0; i < k; ++i) {
            fwrite(arr[i].term, 1, arr[i].len, f);
            fprintf(f, "\t%zu\t%llu\n", i + 1, (unsigned long long)arr[i].freq);
        }
        fclose(f);
        fprintf(stderr, "written %s (%zu terms)\n", out_path, k);

        // Топ-20 в stderr — для быстрой проверки
        fprintf(stderr, "\nTop-20:\n");
        for (size_t i = 0; i < 20 && i < k; ++i) {
            fprintf(stderr, "%3zu  %-20.*s  %llu\n", i + 1,
                    arr[i].len, arr[i].term, (unsigned long long)arr[i].freq);
        }

        free(arr);
        ht_free(ht);
    } catch (const mongocxx::exception& e) {
        fprintf(stderr, "MongoDB error: %s\n", e.what());
        return 1;
    }
    return 0;
}