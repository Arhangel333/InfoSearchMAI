#!/usr/bin/env python3
"""
corpus_stats.py
Метрики корпуса для отчёта по лабораторным работам МАИ "Информационный поиск".

Единицы:
  - Размер «сырых» документов — в байтах (UTF-8)
  - Размер извлечённого текста — в символах (Unicode code points)
  - Средние значения — в тех же единицах
"""

import sys
from pymongo import MongoClient
from collections import defaultdict

# ==================== НАСТРОЙКИ ====================
MONGO_URI = "mongodb://localhost:27017/"
DB_NAME = "crawler"
COLLECTION = "documents"

FIELD_RAW = "content"        # поле с «сырым» HTML
FIELD_TEXT = "text"       # поле с извлечённым текстом
FIELD_DOMEN = "domen"     # поле с доменом/источником
# ==================================================


def connect():
    client = MongoClient(MONGO_URI)
    db = client[DB_NAME]
    return db


def print_table(headers, rows):
    """Печатает таблицу с авто-выравниванием."""
    widths = [len(h) for h in headers]
    for row in rows:
        for i, cell in enumerate(row):
            widths[i] = max(widths[i], len(str(cell)))

    def fmt_row(row):
        return " | ".join(str(row[i]).rjust(widths[i]) for i in range(len(headers)))

    print(" | ".join(h.rjust(widths[i]) for i, h in enumerate(headers)))
    print("-+-".join("-" * w for w in widths))
    for row in rows:
        print(fmt_row(row))


def compute_stats(db):
    col = db[COLLECTION]

    sample = col.find_one()
    if sample is None:
        print("⚠ Коллекция пуста!")
        return

    has_raw = FIELD_RAW in sample
    has_text = FIELD_TEXT in sample

    print(f"Коллекция: {DB_NAME}.{COLLECTION}")
    print(f"Поле сырого HTML: '{FIELD_RAW}' ({'есть' if has_raw else 'НЕТ'})")
    print(f"Поле текста:      '{FIELD_TEXT}' ({'есть' if has_text else 'НЕТ'})")
    print()

    stats_by_domen = defaultdict(lambda: {
        "count": 0,
        "raw_bytes": 0,
        "text_chars": 0,
        "text_count": 0,
    })

    total = {
        "count": 0,
        "raw_bytes": 0,
        "text_chars": 0,
        "text_count": 0,
    }

    cursor = col.find({}, {"_id": 0, FIELD_DOMEN: 1, FIELD_RAW: 1, FIELD_TEXT: 1})
    processed = 0

    for doc in cursor:
        domen = doc.get(FIELD_DOMEN) or "(не указан)"
        s = stats_by_domen[domen]
        s["count"] += 1
        total["count"] += 1

        # Размер сырого HTML в БАЙТАХ (UTF-8)
        if has_raw and doc.get(FIELD_RAW):
            raw_bytes = len(doc[FIELD_RAW].encode("utf-8"))
            s["raw_bytes"] += raw_bytes
            total["raw_bytes"] += raw_bytes

        # Размер извлечённого текста в СИМВОЛАХ
        if has_text and doc.get(FIELD_TEXT):
            text_chars = len(doc[FIELD_TEXT])
            s["text_chars"] += text_chars
            total["text_chars"] += text_chars
            s["text_count"] += 1
            total["text_count"] += 1

        processed += 1
        if processed % 50000 == 0:
            print(f"  Обработано документов: {processed}...")

    print(f"\nВсего обработано: {processed} документов\n")

    # === ТАБЛИЦА ПО ИСТОЧНИКАМ ===
    print("=" * 90)
    print("  СТАТИСТИКА КОРПУСА ПО ИСТОЧНИКАМ")
    print("=" * 90)

    headers = [
        "Источник", "Кол-во док.",
        "Сырой размер (байт)", "Сред. сырой (байт)",
        "Размер текста (симв.)", "Сред. текст (симв.)",
        "Док. с текстом"
    ]
    rows = []

    for domen, s in sorted(stats_by_domen.items(), key=lambda x: x[1]["count"], reverse=True):
        count = s["count"]
        raw_avg = s["raw_bytes"] // count if count > 0 else 0
        text_avg = s["text_chars"] // s["text_count"] if s["text_count"] > 0 else 0

        rows.append([
            domen,
            count,
            s["raw_bytes"],
            raw_avg,
            s["text_chars"],
            text_avg,
            f"{s['text_count']} ({s['text_count']*100//count}%)" if count > 0 else "0",
        ])

    # Итоговая строка
    total_raw_avg = total["raw_bytes"] // total["count"] if total["count"] > 0 else 0
    total_text_avg = total["text_chars"] // total["text_count"] if total["text_count"] > 0 else 0
    rows.append([
        "ИТОГО",
        total["count"],
        total["raw_bytes"],
        total_raw_avg,
        total["text_chars"],
        total_text_avg,
        f"{total['text_count']} ({total['text_count']*100//total['count']}%)" if total["count"] > 0 else "0",
    ])

    print_table(headers, rows)

    # === СВОДКА ДЛЯ ОТЧЁТА (в нужных единицах) ===
    print("\n" + "=" * 60)
    print("  СВОДКА ДЛЯ ОТЧЁТА")
    print("=" * 60)

    print(f"Размер «сырых» документов (байт):           {total['raw_bytes']}")
    print(f"Количество документов:                      {total['count']}")
    print(f"Размер извлечённого текста (символов):      {total['text_chars']}")
    print(f"Средний размер документа (байт):            {total_raw_avg}")
    print(f"Средний объём текста в документе (символов):{total_text_avg}")

    if total["raw_bytes"] > 0:
        ratio = total["text_chars"] / total["raw_bytes"] * 100
        print(f"Доля символов текста в байтах «сырого» HTML:  {ratio:.2f}%")

    print()


def main():
    print("Подключение к MongoDB...")
    db = connect()
    try:
        db.command("ping")
        print("✓ Подключение успешно\n")
    except Exception as e:
        print(f"✗ Ошибка: {e}")
        sys.exit(1)

    compute_stats(db)


if __name__ == "__main__":
    main()