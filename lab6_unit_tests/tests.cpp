// tests.cpp — юнит-тесты для алгоритмов сжатия и TF-IDF
#include <cstdint>
#include <cstdio>
#include <cmath>
#include <cstring>
#include <vector>
#include <string>

// === Копируем сюда тестируемые функции (без изменений) ===
int encode_vbyte(uint32_t num, uint8_t* out) {
    int written = 0;
    while (true) {
        uint8_t byte = num & 0x7F;
        num >>= 7;
        if (num == 0) { out[written++] = byte | 0x80; break; }
        out[written++] = byte;
    }
    return written;
}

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

int decompress_gaps(const uint8_t* in, int size, uint32_t* out) {
    const uint8_t* end = in + size;
    uint32_t cur = 0; int cnt = 0;
    while (in < end) {
        uint32_t gap; in += decode_vbyte(in, &gap);
        cur += gap; out[cnt++] = cur;
    }
    return cnt;
}

int compress_tfs(const uint32_t* in, int n, uint8_t* out) {
    uint8_t* ptr = out;
    for (int i = 0; i < n; ++i) ptr += encode_vbyte(in[i], ptr);
    return (int)(ptr - out);
}

int decompress_tfs(const uint8_t* in, int size, uint32_t* out) {
    const uint8_t* end = in + size;
    int cnt = 0;
    while (in < end) { in += decode_vbyte(in, &out[cnt++]); }
    return cnt;
}

// === Мини-фреймворк для тестов ===
static int tests_run = 0;
static int tests_passed = 0;
static int tests_failed = 0;

#define ASSERT_EQ(a, b, msg) do { \
    tests_run++; \
    if ((a) == (b)) { tests_passed++; } \
    else { \
        tests_failed++; \
        printf("  [FAIL] %s: expected %ld, got %ld\n", msg, (long)(b), (long)(a)); \
    } \
} while(0)

#define ASSERT_NEAR(a, b, eps, msg) do { \
    tests_run++; \
    if (fabs((double)(a) - (double)(b)) < (eps)) { tests_passed++; } \
    else { \
        tests_failed++; \
        printf("  [FAIL] %s: expected %.6f, got %.6f\n", msg, (double)(b), (double)(a)); \
    } \
} while(0)

#define ASSERT_TRUE(cond, msg) do { \
    tests_run++; \
    if (cond) { tests_passed++; } \
    else { \
        tests_failed++; \
        printf("  [FAIL] %s\n", msg); \
    } \
} while(0)

// === Тесты VByte ===
void test_vbyte_roundtrip() {
    printf("[TEST] VByte roundtrip\n");
    uint32_t test_values[] = {0, 1, 5, 127, 128, 255, 300, 1000, 10000, 100000, 1000000, 0xFFFFFFFF};
    uint8_t buf[16];
    
    for (uint32_t val : test_values) {
        int written = encode_vbyte(val, buf);
        uint32_t decoded;
        int read = decode_vbyte(buf, &decoded);
        
        char msg[64];
        snprintf(msg, sizeof(msg), "VByte roundtrip for %u", val);
        ASSERT_EQ(decoded, val, msg);
        ASSERT_EQ(read, written, "read == written");
    }
}

void test_vbyte_sizes() {
    printf("[TEST] VByte sizes\n");
    uint8_t buf[16];
    
    ASSERT_EQ(encode_vbyte(0, buf), 1, "0 -> 1 byte");
    ASSERT_EQ(encode_vbyte(127, buf), 1, "127 -> 1 byte");
    ASSERT_EQ(encode_vbyte(128, buf), 2, "128 -> 2 bytes");
    ASSERT_EQ(encode_vbyte(16383, buf), 2, "16383 -> 2 bytes");
    ASSERT_EQ(encode_vbyte(16384, buf), 3, "16384 -> 3 bytes");
    ASSERT_EQ(encode_vbyte(2097151, buf), 3, "2097151 -> 3 bytes");
    ASSERT_EQ(encode_vbyte(2097152, buf), 4, "2097152 -> 4 bytes");
}

// === Тесты Gap encoding ===
void test_gaps_roundtrip() {
    printf("[TEST] Gap encoding roundtrip\n");
    uint32_t doc_ids[] = {10, 15, 45, 100, 105, 500, 10000};
    int n = sizeof(doc_ids) / sizeof(doc_ids[0]);
    
    uint8_t buf[64];
    int compressed_size = compress_gaps(doc_ids, n, buf);
    
    uint32_t restored[16];
    int restored_n = decompress_gaps(buf, compressed_size, restored);
    
    ASSERT_EQ(restored_n, n, "count preserved");
    for (int i = 0; i < n; ++i) {
        char msg[64];
        snprintf(msg, sizeof(msg), "doc_ids[%d]", i);
        ASSERT_EQ(restored[i], doc_ids[i], msg);
    }
}

void test_gaps_compression_ratio() {
    printf("[TEST] Gap encoding compression\n");
    // Плотный список: гэпы маленькие -> сильное сжатие
    uint32_t dense[] = {1000, 1001, 1002, 1003, 1004, 1005, 1006, 1007, 1008, 1009};
    int n = 10;
    
    uint8_t buf[64];
    int compressed = compress_gaps(dense, n, buf);
    int original = n * sizeof(uint32_t);
    
    ASSERT_TRUE(compressed < original, "compressed < original for dense list");
    printf("    Dense list: %d -> %d bytes (%.2fx)\n", original, compressed, (double)original/compressed);
}

void test_gaps_empty() {
    printf("[TEST] Gap encoding edge cases\n");
    uint8_t buf[16];
    uint32_t out[16];
    
    int sz = compress_gaps(nullptr, 0, buf);
    ASSERT_EQ(sz, 0, "empty input -> 0 bytes");
    
    int restored = decompress_gaps(buf, 0, out);
    ASSERT_EQ(restored, 0, "empty buffer -> 0 elements");
}

// === Тесты TF ===
void test_tfs_roundtrip() {
    printf("[TEST] TF array roundtrip\n");
    uint32_t tfs[] = {1, 3, 1, 5, 2, 1, 10, 1};
    int n = sizeof(tfs) / sizeof(tfs[0]);
    
    uint8_t buf[64];
    int compressed = compress_tfs(tfs, n, buf);
    
    uint32_t restored[16];
    int restored_n = decompress_tfs(buf, compressed, restored);
    
    ASSERT_EQ(restored_n, n, "count preserved");
    for (int i = 0; i < n; ++i) {
        char msg[64];
        snprintf(msg, sizeof(msg), "tfs[%d]", i);
        ASSERT_EQ(restored[i], tfs[i], msg);
    }
}

// === Тесты TF-IDF формулы ===
void test_tfidf_formula() {
    printf("[TEST] TF-IDF formula\n");
    int N = 160659;
    int df = 100;
    int tf = 5;
    
    double idf = log((double)N / df);
    double tfidf = tf * idf;
    
    // Ожидаемое значение: 5 * ln(160659/100) = 5 * ln(1606.59) ≈ 5 * 7.3818 ≈ 36.909
    ASSERT_NEAR(tfidf, 36.909, 0.01, "TF-IDF value");
    ASSERT_NEAR(idf, 7.3818, 0.01, "IDF value");
}

void test_idf_monotonicity() {
    printf("[TEST] IDF monotonicity\n");
    int N = 1000;
    double idf_common = log((double)N / 500);   // частый терм
    double idf_rare = log((double)N / 5);       // редкий терм
    
    ASSERT_TRUE(idf_rare > idf_common, "rare term has higher IDF than common");
}

// === Тесты синхронизации doc_ids и tfs ===
void test_parallel_arrays() {
    printf("[TEST] Parallel arrays sync\n");
    uint32_t doc_ids[] = {1, 5, 10, 20, 50};
    uint32_t tfs[] = {3, 1, 5, 2, 4};
    int n = 5;
    
    uint8_t buf_ids[64], buf_tfs[64];
    int sz_ids = compress_gaps(doc_ids, n, buf_ids);
    int sz_tfs = compress_tfs(tfs, n, buf_tfs);
    
    uint32_t r_ids[16], r_tfs[16];
    int n_ids = decompress_gaps(buf_ids, sz_ids, r_ids);
    int n_tfs = decompress_tfs(buf_tfs, sz_tfs, r_tfs);
    
    ASSERT_EQ(n_ids, n_tfs, "parallel arrays have same length");
    ASSERT_EQ(n_ids, n, "length matches original");
    
    for (int i = 0; i < n; ++i) {
        char msg[64];
        snprintf(msg, sizeof(msg), "pair[%d]", i);
        ASSERT_EQ(r_ids[i], doc_ids[i], msg);
        snprintf(msg, sizeof(msg), "tf[%d]", i);
        ASSERT_EQ(r_tfs[i], tfs[i], msg);
    }
}

// === main ===
int main() {
    printf("========================================\n");
    printf("  Running unit tests\n");
    printf("========================================\n\n");
    
    test_vbyte_roundtrip();
    test_vbyte_sizes();
    test_gaps_roundtrip();
    test_gaps_compression_ratio();
    test_gaps_empty();
    test_tfs_roundtrip();
    test_tfidf_formula();
    test_idf_monotonicity();
    test_parallel_arrays();
    
    printf("\n========================================\n");
    printf("  Results: %d/%d passed, %d failed\n", 
           tests_passed, tests_run, tests_failed);
    printf("========================================\n");
    
    return tests_failed > 0 ? 1 : 0;
}