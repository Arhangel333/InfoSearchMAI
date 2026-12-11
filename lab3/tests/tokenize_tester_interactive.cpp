#include <iostream>
#include <string>
#include <vector>
#include <sstream>
#include <unordered_set>
#include "../tokenizer.h"
#include "../stemmer.h"

int main()
{
    using namespace std;
    
    
    stringstream buffer;
    buffer << cin.rdbuf();
    string text = buffer.str();
    
    if (text.empty()) {
        cout << "Пустой ввод\n";
        return 0;
    }
    
    
    auto tokens = tokenize(text);
    
    vector<string> stems;
    unordered_set<string> unique_tokens;
    unordered_set<string> unique_stems;
    
    stems.reserve(tokens.size());
    
    
    for (const auto& t : tokens) {
        string stem = stem_token(t.text);
        
        stems.push_back(stem);
        unique_tokens.insert(t.text);
        unique_stems.insert(stem);
    }
    
    
    
    
    cout << "1. Токены (" << tokens.size() << "):\n ";
    for (const auto& t : tokens) {
        cout << t.text << " ";
    }
    cout << "\n";
    
    
    cout << "2. СТЕМЫ (" << stems.size() << "):\n ";
    for (const auto& s : stems) {
        cout << s << " ";
    }
    cout << "\n";
    
    
    cout << "3. Уникальные токены (" << unique_tokens.size() << "):\n ";
    for (const auto& ut : unique_tokens) {
        cout << ut << " ";
    }
    cout << "\n";
    
    
    cout << "4. Уникальные стемы (" << unique_stems.size() << "):\n ";
    for (const auto& us : unique_stems) {
        cout << us << " ";
    }
    cout << "\n";
    
    
    auto stats = compute_stats(tokens);
    cout << "\n=== Статистика ===\n";
    cout << "Всего токенов: " << stats.token_count << "\n";
    cout << "Уникальных токенов: " << unique_tokens.size() << "\n";
    cout << "Уникальных стемов: " << unique_stems.size() << "\n";
    cout << "Средняя длина токена: " << stats.avg_length << " символов\n";
    cout << "Мин. длина: " << stats.min_length << ", Макс. длина: " << stats.max_length << "\n";
    
    return 0;
}



// g++ -std=c++17 -O2 -I.. -o p tokenize_tester_interactive.cpp ../tokenizer.cpp ../stemmer.cpp
//  ./p < test_text.txt