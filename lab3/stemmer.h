#ifndef STEMMER_H
#define STEMMER_H
#include <string>

// Принимает токен (UTF-8), возвращает его основу (стем) в UTF-8.
std::string stem_token(const std::string& token);

#endif