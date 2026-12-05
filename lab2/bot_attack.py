import subprocess
import time
import sys

# Список прокси для ботов
PROXIES = [
"http://187.190.114.59:999",
"http://118.97.164.19:8080",
"http://77.50.183.34:8080",
"http://193.124.33.31:2052",
"http://79.174.63.114:8081",
"http://188.226.89.87:8080",
"http://185.153.92.1:3128",
"http://93.177.126.101:8088"
]

def start_bot(proxy, bot_id):
    """Запускает бота и возвращает словарь с его данными"""
    log_file = f"bot_{bot_id}.log"
    print(f"[INFO] Запуск бота {bot_id} с прокси: {proxy}")
    
    # Открываем файл для записи логов (в режиме добавления)
    log_fh = open(log_file, "a", encoding="utf-8")
    
    # Команда для запуска
    cmd = ["python3", "db_load_html.py", "2config.yaml", "-proxy", proxy]
    
    # Запускаем процесс, перенаправляя stdout и stderr в лог-файл
    process = subprocess.Popen(
        cmd,
        stdout=log_fh,
        stderr=subprocess.STDOUT,
        text=True
    )
    
    return {
        "id": bot_id,
        "proxy": proxy,
        "process": process,
        "log_fh": log_fh
    }

def main():
    bots = []
    
    # 1. Первоначальный запуск всех ботов
    for i, proxy in enumerate(PROXIES, start=1):
        bots.append(start_bot(proxy, i))
        
    print(f"\n[INFO] Успешно запущено {len(bots)} ботов.")
    print("[INFO] Логи пишутся в файлы bot_1.log, bot_2.log и т.д.")
    print("[INFO] Нажмите Ctrl+C для корректной остановки всех ботов.\n")
    
    try:
        # 2. Бесконечный цикл мониторинга
        while True:
            for bot in bots:
                # poll() возвращает None, если процесс всё ещё работает.
                # Если процесс умер, он возвращает код завершения (например, 1 или -9)
                if bot["process"].poll() is not None:
                    print(f"[WARN] Бот {bot['id']} (прокси: {bot['proxy']}) упал с кодом {bot['process'].returncode}.")
                    print(f"[INFO] Перезапуск бота {bot['id']} через 2 секунды...")
                    
                    time.sleep(2)
                    
                    # Перезапускаем бота и обновляем объект процесса в словаре
                    bot["process"] = start_bot(bot["proxy"], bot["id"])["process"]
            
            # Небольшая пауза, чтобы не нагружать процессор проверками вхолостую (100% CPU)
            time.sleep(1)
            
    except KeyboardInterrupt:
        # 3. Корректное завершение при нажатии Ctrl+C
        print("\n[INFO] Получен сигнал остановки. Завершаем все процессы...")
        for bot in bots:
            bot["process"].terminate()  # Посылаем SIGTERM
            bot["log_fh"].close()       # Закрываем файл логов
        
        # Ждём, пока все процессы действительно завершатся
        for bot in bots:
            bot["process"].wait()
            
        print("[INFO] Все боты успешно остановлены.")
        sys.exit(0)

if __name__ == "__main__":
    main()