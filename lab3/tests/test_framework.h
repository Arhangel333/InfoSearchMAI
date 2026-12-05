#ifndef TEST_FRAMEWORK_H
#define TEST_FRAMEWORK_H

#include <string>
#include <vector>
#include <iostream>
#include <functional>
#include <chrono>

// Структура результата теста
struct TestResult {
    std::string name;
    bool passed;
    std::string message;
    long long duration_us;
};

// Глобальный регистратор тестов
class TestRegistry {
public:
    struct TestCase {
        std::string name;
        std::function<bool(std::string&)> func;
    };
    
    static TestRegistry& instance() {
        static TestRegistry reg;
        return reg;
    }
    
    void addTest(const std::string& name, std::function<bool(std::string&)> func) {
        tests.push_back({name, func});
    }
    
    const std::vector<TestCase>& getTests() const { return tests; }
    
private:
    std::vector<TestCase> tests;
};

// Макрос для регистрации теста
#define TEST(name) \
    bool test_##name(std::string& errorMsg); \
    struct TestRegistrar_##name { \
        TestRegistrar_##name() { \
            TestRegistry::instance().addTest(#name, test_##name); \
        } \
    }; \
    static TestRegistrar_##name registrar_##name; \
    bool test_##name(std::string& errorMsg)

// Макросы для проверок
#define ASSERT_TRUE(cond) \
    if (!(cond)) { \
        errorMsg = std::string("ASSERT_TRUE failed: ") + #cond + \
                   " at " + __FILE__ + ":" + std::to_string(__LINE__); \
        return false; \
    }

#define ASSERT_FALSE(cond) ASSERT_TRUE(!(cond))

#define ASSERT_EQ(a, b) \
    if ((a) != (b)) { \
        errorMsg = std::string("ASSERT_EQ failed: ") + #a + " != " + #b + \
                   " at " + __FILE__ + ":" + std::to_string(__LINE__); \
        return false; \
    }

#define ASSERT_NE(a, b) \
    if ((a) == (b)) { \
        errorMsg = std::string("ASSERT_NE failed: ") + #a + " == " + #b + \
                   " at " + __FILE__ + ":" + std::to_string(__LINE__); \
        return false; \
    }

// Запуск всех тестов
inline int runAllTests(const std::string& filter = "") {
    auto& tests = TestRegistry::instance().getTests();
    
    std::cout << "========================================\n";
    std::cout << "Запуск тестов\n";
    std::cout << "========================================\n\n";
    
    int passed = 0, failed = 0, skipped = 0;
    std::vector<TestResult> results;
    
    for (const auto& test : tests) {
        if (!filter.empty() && test.name.find(filter) == std::string::npos) {
            ++skipped;
            continue;
        }
        
        std::string errorMsg;
        auto start = std::chrono::high_resolution_clock::now();
        bool ok = false;
        
        try {
            ok = test.func(errorMsg);
        } catch (const std::exception& e) {
            errorMsg = std::string("Exception: ") + e.what();
            ok = false;
        } catch (...) {
            errorMsg = "Unknown exception";
            ok = false;
        }
        
        auto end = std::chrono::high_resolution_clock::now();
        auto duration = std::chrono::duration_cast<std::chrono::microseconds>(end - start);
        
        TestResult result;
        result.name = test.name;
        result.passed = ok;
        result.message = errorMsg;
        result.duration_us = duration.count();
        results.push_back(result);
        
        if (ok) {
            std::cout << "[ PASS ] " << test.name 
                      << " (" << duration.count() << " мкс)\n";
            ++passed;
        } else {
            std::cout << "[ FAIL ] " << test.name << "\n";
            std::cout << "         " << errorMsg << "\n";
            ++failed;
        }
    }
    
    std::cout << "\n========================================\n";
    std::cout << "Итого: " << passed << " пройдено, " 
              << failed << "провалено";
    if (skipped > 0) std::cout << ", " << skipped << "пропущено";
    std::cout << "\n========================================\n";
    
    return failed > 0 ? 1 : 0;
}

#endif // TEST_FRAMEWORK_H