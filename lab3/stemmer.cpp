#include "stemmer.h"
#include "third_party/russian_stem.h" // путь к библиотеке
#include <locale>
#include <codecvt>

std::string stem_token(const std::string& token) {
    // Конвертация UTF-8 -> wstring (Oleander работает с wstring)
    std::wstring_convert<std::codecvt_utf8<wchar_t>> converter;
    std::wstring wtoken = converter.from_bytes(token);
    
    stemming::russian_stem<> stemmer;
    stemmer(wtoken); // изменяет wtoken на месте
    
    // Конвертация обратно wstring -> UTF-8
    return converter.to_bytes(wtoken);
}