#!/usr/bin/env python3
"""
check_content_size.py
Проверяет размер поля content у одного документа в байтах.
"""

from pymongo import MongoClient

MONGO_URI = "mongodb://localhost:27017/"
DB_NAME = "crawler"
COLLECTION = "documents"
FIELD = "content"  # поле для проверки

sources = {"ria.ru", "dota2.ru", "https://www.reddit.com"}
#sources = ["ria.ru", "dota2.ru", "www.reddit.com"]

def main():
    client = MongoClient(MONGO_URI)
    db = client[DB_NAME]
    col = db[COLLECTION]

    for source in sources:
        # Находим первый документ, где есть поле content
        doc = col.find_one({"domen": source, FIELD: {"$exists": True}})

        if doc is None:
            print(f"Документы с полем '{FIELD}' не найдены!")
            return

        content = doc.get(FIELD)

        if content is None:
            print(f"Поле '{FIELD}' равно None")
            return

        # Размер в символах
        chars = len(content)
        # Размер в байтах UTF-8
        bytes_size = len(content.encode("utf-8"))

        print(f"URL: {doc.get('url', 'не указан')}")
        print(f"Домен: {doc.get('domen', 'не указан')}")
        print(f"doc_id: {doc.get('doc_id', 'не указан')}")
        print()
        print(f"Поле: '{FIELD}'")
        print(f"Размер в символах: {chars}")
        print(f"Размер в байтах (UTF-8): {bytes_size}")
        print()
        print(f"Первые 200 символов:")
        print("-" * 60)
        print(content[:200])
        print("-" * 60)


if __name__ == "__main__":
    main()