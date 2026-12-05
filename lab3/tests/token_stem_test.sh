#!/bin/bash

# Переходим в папку, где лежит скрипт
cd "$(dirname "$0")"

# Пути к исходникам (они в родительской папке)
TOKENIZER_CPP="../tokenizer.cpp"
STEMMER_CPP="../stemmer.cpp"

echo "========================================"
echo "Сборка и запуск автотестов"
echo "========================================"

# Проверка наличия исходников
if [ ! -f "$TOKENIZER_CPP" ]; then
    echo "ОШИБКА: не найден $TOKENIZER_CPP"
    exit 1
fi
if [ ! -f "$STEMMER_CPP" ]; then
    echo "ОШИБКА: не найден $STEMMER_CPP"
    exit 1
fi

# Компиляция тестов токенизатора
echo "[1/2] Тесты токенизатора..."
g++ -std=c++17 -O2 test_tokenizer.cpp "$TOKENIZER_CPP" -o test_tokenizer_bin 2> build_err.log
if [ $? -ne 0 ]; then
    echo "ОШИБКА компиляции:"
    cat build_err.log
    exit 1
fi
echo "OK"

# Компиляция тестов стеммера
echo "[2/2] Тесты стеммера..."
g++ -std=c++17 -O2 test_stemmer.cpp "$STEMMER_CPP" -o test_stemmer_bin 2>> build_err.log
if [ $? -ne 0 ]; then
    echo "ОШИБКА компиляции:"
    cat build_err.log
    exit 1
fi
echo "OK"

echo ""
echo "========================================"
echo "Запуск тестов токенизатора"
echo "========================================"
./test_tokenizer_bin
T1=$?

echo ""
echo "========================================"
echo "Запуск тестов стеммера"
echo "========================================"
./test_stemmer_bin
T2=$?

echo ""
echo "========================================"
if [ $T1 -eq 0 ] && [ $T2 -eq 0 ]; then
    echo "Все тесты пройдены ✓"
    exit 0
else
    echo "Есть проваленные тесты ✗"
    exit 1
fi