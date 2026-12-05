from pymongo import MongoClient
import yaml
import os
import sys 
import datetime
import requests
from email.utils import format_datetime, parsedate_to_datetime
from datetime import datetime, timezone
import trafilatura
import time


HEADERS = {
    "User-Agent": "Mozilla/5.0 (Windows NT 10.0; Win64; x64) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/157.0.0.0 Safari/537.36",
    "Accept": "application/xml, text/xml, */*",
}


proxy = "http://193.124.33.31:2052"  # скопированный IP:порт 
PROXY = {"http": proxy, "https": proxy}

pid = os.getpid()
LAST_MOD = "last_modified_ts"
TERMINAL_LOGS = f"logs/{pid}terminal_log.txt"
v = 0
true_work = 1
logs = 1
terminal_loging = 0
terminal_in_file = 0

timeout_var = 5

curr_doc_id = 0
need_proxy = 1 

def myprint(text):
    if(v):
        print(text)
        
def IsNeedUpdate(last_mod, doc):
    """ Сравнивает время обнавления сайта и в бд
    принимает с сайта в формате GMT и переводит в datatime
    из бд в формате datatime
    """
    if(last_mod):
        old_ts = doc.get(LAST_MOD)                               #time fom table
        lm_ts = parsedate_to_datetime(last_mod)                     #time from site

        if old_ts is None:
            print("Страницу надо скачать>>>")
            return True
        else:
            try:
                old_ts = datetime.fromisoformat(old_ts)
            except (TypeError, ValueError) as e:
                print(f"битая дата в БД {old_ts!r}: {e}")
                
                return True
            if old_ts.tzinfo is None:
                    old_ts = old_ts.replace(tzinfo=timezone.utc)
            if lm_ts > old_ts:
                myprint("Страница изменилась")
                return True
                # обновить html и last_modified_ts
    
        return False
        
    else:
        print(f"no datatime on {doc["url"]}")
        return False
    
def GetContent(doc):
    try:
        url = doc["url"]
        global need_proxy
        if need_proxy:
            r = requests.get(doc["url"], timeout=15, headers=HEADERS, proxies=PROXY)
        else:
            r = requests.get(doc["url"], timeout=15, headers=HEADERS)
        
        # ПРОВЕРКА КОДА ОТВЕТА
        if r.status_code != 200:
            with open(TERMINAL_LOGS, "a") as f:
                f.write(f"Ошибка {r.status_code} для {url} время: {datetime.now()}\n")
            exit(0) 
    except Exception as e:
        print(f"ошибка: {e}")
        return None 
    content = r.text
    return content



def GetTextFromHTML(doc):
    char_count = 0
    word_count = 0
                
                
                
    url = doc.get('url')
    myprint(url)
    

    
    html = GetContent(doc)
              
    text = trafilatura.extract(html)
    
    if text:
            # Размер в символах (с пробелами)
            char_count = len(text)
            # Количество слов
            word_count = len(text.split())
            success = 1
            
            global curr_doc_id
            curr_doc_id = doc.get("doc_id")
            
            if logs:
                with open("test_text_from_html.txt", "a") as f:
                    f.write("\n\n")
                    f.write(f"{datetime.now()}\n\n")
                    f.write("doc_id ")
                    f.write(str(doc.get("doc_id")))
                    f.write("\n")
                    f.write("PID: ")
                    f.write(str(pid))
                    f.write("\n")
                    f.write(url)
                    f.write(":\n")
                    f.write(text)
                    f.write(f"\nСимволов: {char_count}")
                    f.write(f"\nСлов: {word_count}")
                
    else:
        success = 0       
        if logs:
            with open("test_text_from_html.txt", "a") as f:
                f.write("doc_id ")
                f.write(str(doc.get("doc_id")))
                f.write("\n")
                f.write(url)
                f.write(":\n")
                
                f.write("Не удалось извлечь текст")
    
    
    
    
    
            
            
    return html, text, char_count, word_count, success
    
    
def PasteTextToDB(db, doc, html, text, char_count, word_count, now):
    if true_work:
        return db.documents.update_one({"_id": doc["_id"]}, {"$set": {LAST_MOD: str(now), "content": html, "text": text, "char_count": char_count, "word_count": word_count}})
    else:
        return 0
    
    
    
def main():
    if len(sys.argv) < 2:
        print("Usage: python <programm> <input.yaml> ")
        print("Example:")
        print("  python db_test.py config.yaml")   
        sys.exit(1)

    file = sys.argv[1]
    
    if "-proxy" in sys.argv:
        idx = sys.argv.index("-proxy")
        if idx + 1 < len(sys.argv):
            global proxy
            proxy = sys.argv[idx + 1]
        else:
            print("Expected arg_proxy after -proxy")
        print(f"Using proxy: {proxy}") 
    else:
        global need_proxy
        need_proxy = 0        
        print(f"No Using proxy")

    with open(file, "r") as f:
        yam = yaml.safe_load(f)

    db_client = yam["db"]["client"]
    db_login = yam["db"]["login"]
    db_pass = yam["db"]["password"]
    
    client = MongoClient(db_client)
    db = client["crawler"]
                                                          
    
    #db.createtable("test")
    db = client["crawler"]  
    
    
    
    start_point = int(yam["logic"]["start_with"])
    end_point = int(yam["logic"]["end_with"])
    try:
        counter = 0
        db_success = 0
        db_errors = 0
        success_count = 0
        extract_text_error = 0
        continue_work = 1
        last_count_db = 0
        myprint("starting cycle")
        while(True):
            
            
            if(start_point + counter > end_point):
                            print("End point reached")
                            return 0
                        
            if counter % 1000 == 0:
                            print(f"Текущая позиция:{start_point + counter} обработано {counter} добавлено {success_count} ошибки: {extract_text_error} продолжаем обкачку...")
                        
            now = datetime.now()
            timestamp = int(now.timestamp())
            
            
            ## развилка для поиска по doc_id
            if start_point != 0:
                doc = db.documents.find_one_and_update(
                                {"doc_id": start_point + counter},       # фильтр: нет content
                                {"$set": {
                                    "time": str(now),
                                    "Unix_time": timestamp
                                }},
                                return_document=True,
                            ) 
                
                if doc is None:
                    print(f"Ошибка: Документ {start_point + counter} не найден")
                    counter += 1
                    return 0
                if doc.get("content"):
                    counter += 1
                    continue
                
            else:
                doc = db.documents.find_one_and_update(
                    {"content": {"$exists": False}, 
                    "time": {"$exists": False}},       # фильтр: нет content
                    {"$set": {
                        "time": str(now),
                        "Unix_time": timestamp
                    }},
                    return_document=True,
                ) 
            
            if doc is None:
                print("Больше нет задач")
                print(f"Вышли на doc_id {start_point + counter}")
                break

            content = GetContent(doc)
            
            if content is None:
                print(f"None content on url: {doc["url"]}")
            else:
                
                html, text, char_count, word_count, success = GetTextFromHTML(doc)
                if success:
                    success_count += 1
                else:
                    extract_text_error +=1
                    continue
                
                db_paste_success = PasteTextToDB(db, doc, html, text, char_count, word_count, now)
                if not db_paste_success:
                    db_errors +=1
                    myprint("Error on writing to database")
                else:
                    db_success +=1
                #db.documents.update_one({"_id": doc["_id"]}, {"$set": {LAST_MOD: str(now), "text": text}})

            if terminal_in_file:
                with open(TERMINAL_LOGS, "a") as f:
                    f.write(f"\n{pid}: Прогресс: {counter} doc_id {curr_doc_id} время: {datetime.now() - now} {proxy}\n")         
                #print(f"{pid}: Прогресс: {counter}\n", end="", flush=True)
            
            if not terminal_loging:
                print(f"{pid}: Прогресс: {counter} doc_id {curr_doc_id} время: {datetime.now() - now} {proxy}")  
            
            counter+=1
            if counter % yam["logic"]["check_interval"] == 0:
                with open(file, "r") as fl:
                    try:
                        yam = yaml.safe_load(fl)
                        if yam["logic"]["db_bot"] == "stop":
                            print(f"Получено прерывание из {file} Остановились на {counter}")
                            return counter
                    except (FileNotFoundError, yaml.YAMLError) as e:
                        print(f"не могу прочитать конфиг: {e}")
    
            
            

            
            
                
                
            
            
            
            time.sleep(timeout_var)
            myprint(doc["url"])
    except KeyboardInterrupt:
        print(f"Текущая позиция:{counter} ({start_point + counter}) Ctrl+C exit")
        print(f"Successfully extracted: {success_count}, Extract errors: {extract_text_error}\n")
        print(f"Successfully wrote: {db_success}, Write on db errors: {db_errors}\n")
        return 0
            
        
if __name__ == "__main__":
    main()