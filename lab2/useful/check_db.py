from pymongo import MongoClient
import sys
import os

# Добавляем родительскую директорию в путь поиска модулей
sys.path.append(os.path.abspath(os.path.join(os.path.dirname(__file__), '..')))

import main_crawler_bot
from main_crawler_bot import init_doc_counter

url = "https://ria.ru/20260417/es-2087571421.html"


client = MongoClient("mongodb://localhost:27017/")
db = client["crawler"]



# Вариант 1: text отсутствует или пустой
doc = db.documents.find_one(
    {"$or": [
        {"text": {"$exists": False}},
        {"text": ""},
        {"text": None}
    ]},
    sort=[("doc_id", 1)]  # сортировка по возрастанию
)

if doc:
    print("Первый doc_id без текста:", doc["doc_id"])