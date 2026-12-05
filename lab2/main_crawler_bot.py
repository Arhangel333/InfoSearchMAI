"""
sitemap_parser.py

Рекурсивно обходит sitemap (индекс → вложенные urlset'ы),
собирает все <loc> и пишет в файл, пока не наберёт лимит.
"""


#for selenium
from urllib.parse import urljoin, urlparse
from selenium.webdriver.common.by import By
from selenium.webdriver.chrome.service import Service
from selenium.webdriver.chrome.options import Options
from selenium import webdriver
from bs4 import BeautifulSoup
from pymongo import MongoClient
import pickle
#import selenium


#for sitemap
import sys
import yaml
import time
import gzip
import io
import xml.etree.ElementTree as ET
from urllib.parse import urljoin
from pprint import pprint
import requests
from pymongo import MongoClient

v = 1 #verbose output
truework = 1
true_paste_into_db = 1
logs = 1

#сколько ждать загрузки страницы
page_load_timeout = 10


current_doc_id = 1000000        # на всякий чтобы не удалить бд


NS = {"sm": "http://www.sitemaps.org/schemas/sitemap/0.9"}


stats = {
    "files_ok": 0,
    "files_failed": 0,
    "urls_collected": 0,
}



HEADERS = {
    "User-Agent": "Mozilla/5.0 (Windows NT 10.0; Win64; x64) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/157.0.0.0 Safari/537.36",
    "Accept": "application/xml, text/xml, */*",
}

#++++++++++++++++++++++++++++  for selenium mode   +++++++++++++++++++++++++++++++++++++++++++++++++++++++

options = Options()
#options.add_argument("--headless=new")   # без окна
options.add_argument("--no-sandbox")     # для Docker/Linux
options.add_argument("--disable-dev-shm-usage")
options.add_argument("--user-data-dir=/mnt/c/Users/Me/AppData/Local/Google/Chrome/User Data")

#driver = webdriver.Chrome(options=options)


service = Service(
    log_output="chromedriver.log",
    service_args=["--verbose"]
)

def myprint(text):
    if(v):
        print(text)
        
def same_host(url: str, domen: str) -> bool:
    myprint(f"check -----> {domen} in {url}")
    nowww = domen.replace("www.", "")
    return domen in url or nowww in url



import pymongo

def init_doc_counter(db):
    """
    Инициализация счётчика doc_id:
    1. Считает документы с url
    2. Находит максимальный doc_id
    3. Если есть дырки — находит первую свободную
    4. Возвращает doc_id для следующей вставки
    """
    
    # 1. Считаем документы с url
    count_with_url = db.documents.count_documents({"url": {"$exists": True}})
    myprint(f"Документов с url в БД: {count_with_url}")
    
    # 2. Находим максимальный doc_id
    max_doc = db.documents.find_one(
        {"doc_id": {"$exists": True}},
        sort=[("doc_id", -1)]
    )
    max_id = max_doc["doc_id"] if max_doc and "doc_id" in max_doc else 0
    myprint(f"Максимальный doc_id в БД: {max_id}")
    
    # 3. Проверяем совпадение
    if count_with_url == max_id:
        # Всё хорошо, дырок нет
        next_id = max_id + 1
        myprint(f"Дырок нет. Начинаем с doc_id = {next_id}")
        return next_id
    
    # 4. Есть дырки — ищем первую свободную
    myprint(f"Обнаружены дырки! count={count_with_url}, max={max_id}")
    
    # Получаем все занятые doc_id (отсортированные)
    occupied_ids = set(
        doc["doc_id"] for doc in db.documents.find(
            {"doc_id": {"$exists": True}},
            {"doc_id": 1, "_id": 0}
        ).sort("doc_id", 1)
    )
    
    # Ищем первую дырку от 1 до max_id + 1
    first_free = None
    for i in range(1, max_id + 2):
        if i not in occupied_ids:
            first_free = i
            break
    
    myprint(f"Первая свободная дырка: doc_id = {first_free}")
    return first_free


def push_doc(url, domen, db):
    """Вставка документа. Управляет глобальным current_doc_id."""
    global current_doc_id
    
    # Проверка дубликата по url
    existing = db.documents.find_one({"url": url})
    if existing:
        myprint(f"URL уже есть в БД (doc_id={existing.get('doc_id')}), пропускаем: {url}")
        return  # ID не расходуется
    
    if not true_paste_into_db:
        myprint(f"[dry-run] url={url}, domen={domen}, doc_id={current_doc_id}")
        current_doc_id += 1
        return
    
    # Пытаемся вставить
    while True:
        try:
            db.documents.insert_one({
                "url": url,
                "domen": domen,
                "doc_id": current_doc_id
            })
            myprint(f"Вставлен doc_id={current_doc_id}: {url}")
            break # Успех, выходим из цикла
        except pymongo.errors.DuplicateKeyError:
            myprint(f"doc_id={current_doc_id} занят, ищем следующий...")
            current_doc_id = find_next_free_id(db, current_doc_id)
            continue
        except Exception as e:
            myprint(f"Ошибка вставки: {e}")
            return
    
    # Логирование в файл
    if logs:
        with open("docs_output.txt", "a", encoding="utf-8") as pf:
            pf.write(f"{current_doc_id}\n{url}\n{domen}\n")
    
    # Увеличиваем глобальный счётчик для следующего вызова
    current_doc_id += 1


def find_next_free_id(db, start_from):
    """Находит следующий свободный doc_id начиная с start_from"""
    # Получаем все doc_id >= start_from
    occupied = set(
        doc["doc_id"] for doc in db.documents.find(
            {"doc_id": {"$gte": start_from}},
            {"doc_id": 1, "_id": 0}
        )
    )
    
    candidate = start_from
    while candidate in occupied:
        candidate += 1
    
    return candidate

def scroll_and_collect(
    driver,
    db: str,
    link_selector: str = "a[href]",
    step_px: int = 600,          # сколько пикселей за раз
    pause: float = 1.0,          # пауза между скроллами
    max_steps: int = 1000000,        # предохранитель от бесконечности
    domen: str = "",            # для фильтрации чужих ссылок
    max_urls: int = 1000000,         # не больше 1 000 000 на финальном парсе
    max_scroll: int = 0,
) -> list[str]:
    """
    Плавно прокручивает страницу и собирает все ссылки.
    Возвращает список уникальных абсолютных URL.
    """
    time.sleep(5.0)
    myprint("starting Collect")

    collected: set[str] = set()
    y = 0
    last_height = 0
    stuck_count = 0

    for step in range(max_steps):
        if len(collected) > max_urls:
            myprint("1.000.000 COLLECTED")
            break
        myprint(f"step {step}")
        # 1. прокрутить вниз на step_px
        y += step_px
        if max_scroll:
            driver.execute_script("window.scrollTo(0, document.body.scrollHeight);")
        else:
            driver.execute_script(f"window.scrollTo(0, {y});")
        time.sleep(pause)

        # 2. текущая высота страницы
        height = driver.execute_script("return document.body.scrollHeight")

        # 3. собрать ссылки из DOM прямо сейчас
        elements = driver.find_elements(By.CSS_SELECTOR, link_selector)
        # берём только те, что появились после прошлого шага
        elements = elements[len(collected):]
        new_count = 0
        for el in elements:
            href = el.get_attribute("href")
            myprint(href)
            if not href:
                myprint("no href found")
                continue
            # фильтр мусора
            if href.startswith(("javascript:", "mailto:", "tel:", "#")):
                myprint("href contains trash")
                continue
            # фильтр по домену (если задан)
            myprint(domen)
            if same_host(href, domen):
                if href not in collected:
                    collected.add(href)
                    with open("part_output.txt", "a") as pf:
                        pf.write(href + "\n")
                        if truework:
                            push_doc(href, domen, db)
                                                        
                    new_count += 1
                else:
                    myprint(f"href is in the collection already ({href})")
            else:
                myprint(f"bad host ({href})")
        else:
            myprint("No elements collected")
        print(f"[step {step+1}] y={y}, height={height}, "
              f"ссылок всего={len(collected)}, новых={new_count}")

        # 4. проверяем, растёт ли страница
        if height == last_height and new_count == 0:
            stuck_count += 1
            if stuck_count >= 3:   # три шага подряд без изменений — вниз
                # скролл — в самый низ
                driver.execute_script("window.scrollTo(0, document.body.scrollHeight);")
                time.sleep(pause)
                if stuck_count >= 5:   # 5 шагов подряд без изменений — стоп
                    print("Контент больше не подгружается")
                    break
        else:
            stuck_count = 0
        last_height = height

        # 5. дошли до конца страницы
        if y >= height:
            # последний скролл — в самый низ
            driver.execute_script("window.scrollTo(0, document.body.scrollHeight);")
            time.sleep(pause)
            # ещё раз собираем
            for el in driver.find_elements(By.CSS_SELECTOR, link_selector):
                href = el.get_attribute("href")
                if href and not href.startswith(("javascript:", "mailto:", "tel:", "#")):
                    if not domen or same_host(href, domen):
                        collected.add(href)
            break
    else:
        myprint("step break")
    return sorted(collected)
#++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++

def myprint(text):
    if(v):
        print(text)

def fetch(url: str, timeout: int = 30) -> bytes | None:
    """Скачивает URL, распаковывая gzip."""
    try:
        r = requests.get(url, headers=HEADERS, timeout=timeout)
        r.raise_for_status()
        content = r.content

        
        if content[:2] == b"\x1f\x8b":
            content = gzip.decompress(content)

        return content
    except requests.RequestException as e:
        print(f"  [error] {url}: {e}", file=sys.stderr)
        stats["files_failed"] += 1
        return None

import time

def try_robots_txt(domen, max_retries=3):
    url = domen + "/robots.txt"
    
    for attempt in range(max_retries):
        try:
            response = requests.get(url, timeout=10, headers=HEADERS)
            
            if response.status_code == 200:
                myprint("страница есть")
                return response
            elif response.status_code == 404:
                myprint("страницы нет")
                return response
            elif response.status_code == 403:
                myprint("доступ запрещён")
                return response
            elif response.status_code == 502:
                wait_time = 5 * (attempt + 1)
                myprint(f"502 Bad Gateway. Попытка {attempt + 1}/{max_retries}. Ждем {wait_time} сек...")
                time.sleep(wait_time)
                continue
            elif response.status_code in (500, 503, 504):
                wait_time = 5 * (attempt + 1)
                myprint(f"Серверная ошибка {response.status_code}. Попытка {attempt + 1}/{max_retries}. Ждем {wait_time} сек...")
                time.sleep(wait_time)
                continue
            else:
                myprint(f"другой статус: {response.status_code}")
                return response
                
        except requests.exceptions.Timeout:
            myprint(f"Timeout на попытке {attempt + 1}/{max_retries}")
            time.sleep(5)
            continue
        except requests.exceptions.RequestException as e:
            myprint(f"Ошибка сети: {e}")
            time.sleep(5)
            continue
    
    myprint(f"Не удалось получить {url} после {max_retries} попыток")
    return None


def parse_sitemap(content: bytes) -> tuple[list[str], list[str]]:
    """
    Парсит XML.
    Возвращает (urls, sub_sitemaps):
      urls — ссылки на страницы (<loc> внутри <url>)
      sub_sitemaps — ссылки на вложенные sitemap (<loc> внутри <sitemap>)
    """
    try:
        root = ET.fromstring(content)
    except ET.ParseError as e:
        print(f"  [parse error] {e}", file=sys.stderr)
        return [], []

    tag = root.tag.split("}")[-1]   

    urls = []
    sub_sitemaps = []

    if tag == "urlset":
        for loc in root.findall(".//{*}loc", NS):
            if loc.text:
                urls.append(loc.text.strip())

    elif tag == "sitemapindex":
        for loc in root.findall(".//sm:sitemap/sm:loc", NS):
            if loc.text:
                sub_sitemaps.append(loc.text.strip())

    else:
        print(f"  [warn] неизвестный корень: {tag}", file=sys.stderr)

    return urls, sub_sitemaps


def crawl_sitemap(start_url: str,
                  out_file,
                  db,
                  limit: int = 1_000_000,
                  delay: float = 0.3,
                  max_depth: int = 10) -> None:
    """
    Рекурсивно обходит sitemap, начиная с start_url.
    Пишет все найденные страницы в out_file.
    Останавливается при достижении limit.
    """
    queue = []
    for item in start_url:
        queue.append((item, 0))
    seen_sitemaps = set()   

    while queue:
        if stats["urls_collected"] >= limit:
            print(f"\nДостигнут лимит: {limit}")
            return

        url, depth = queue.pop(0)

        if url in seen_sitemaps:
            continue
        if depth > max_depth:
            print(f"  [skip] превышена глубина: {url}", file=sys.stderr)
            continue

        seen_sitemaps.add(url)
        print(f"[{stats['files_ok'] + stats['files_failed'] + 1}] "
              f"depth={depth} → {url}")

        content = fetch(url)
        if content is None:
            continue

        stats["files_ok"] += 1
        urls, sub_sitemaps = parse_sitemap(content)

        
        for page_url in urls:
            if stats["urls_collected"] >= limit:
                print(f"Собрано страниц больше {limit}")
                return
            if truework:
                if not db.documents.find_one({"url": page_url}):
                
                    push_doc(page_url, urlparse(page_url).netloc, db)
                    
                    
                    """ # 1. Атомарно получаем следующий ID
                    counter = db.counters.find_one_and_update(
                        {"_id": "doc_seq"},
                        {"$inc": {"seq": 1}},
                        upsert=True,
                        return_document=True
                    )
                    
                    new_doc_id = counter["seq"]
                    
                    # 2. Вставляем документ сразу с doc_id
                    db.documents.insert_one({
                        "url": page_url, 
                        "domen": urlparse(page_url).netloc,
                        "doc_id": new_doc_id  # Уникальный номер из счетчика
                    }) """
            else:
                myprint(page_url + "\n")
                out_file.write(page_url + "\n")
            stats["urls_collected"] += 1

            if stats["urls_collected"] % 10_000 == 0:
                print(f"  ... собрано {stats['urls_collected']} URL")
                out_file.flush()

        print(f"  страниц: {len(urls)}, вложенных sitemap: {len(sub_sitemaps)}, "
              f"всего собрано: {stats['urls_collected']}")

        
        for sub in sub_sitemaps:
            if sub not in seen_sitemaps:
                queue.append((sub, depth + 1))

        time.sleep(delay)   
    else:
        print("End of sitemap")    
    print("End of sitemap return")
    return


    
def parse_robots_directives(domen):
    response = try_robots_txt(domen)
    #response = requests.get(domen + "/robots.txt", headers=HEADERS)
        
    
    response = response.text.split('\n')
    myprint(response)
    robots_json = {}
    current_dict = {}
    for line in response:
        line = line.strip()
        if ":" not in line or line.startswith('#'):
            continue
        key, val = line.split(':', 1)
        key = key.strip().lower()
        val = val.strip()
        #print(key, val)
        if key.lower() == 'user-agent' or key.lower() == 'sitemap':
            if key.lower() == 'sitemap':
                robots_json.setdefault("__global__", {})
                current_dict = robots_json["__global__"]
                current_dict.setdefault(key, set()).add(val)
                continue
            robots_json.setdefault(key, {})
            robots_json[key].setdefault(val, {})
            current_dict = robots_json["user-agent"][val]
            continue
        current_dict.setdefault(key, set()).add(val)


    if "__global__" in robots_json and "sitemap" in robots_json["__global__"]:
        
        return robots_json
    else:
        return None



def get_robots_args(robots_json, my_agent):
    if robots_json.get("__global__"):
        if robots_json["__global__"].get("sitemap"):
            myprint(robots_json["__global__"]["sitemap"])
        else:
            print("Error no sitemap in robots.txt", file=sys.stderr)
            if truework:
                exit(0)
    else:
        print("Error no __global__ in robots.txt", file=sys.stderr)
        if truework:
            exit(0)
    
    if not robots_json["user-agent"].get(my_agent):
        my_agent = '*'
    if not robots_json["user-agent"].get(my_agent):
        print("Error no user-agents in robots.txt", file=sys.stderr)
        if truework:
            exit(0)
        
    
    try:
        allow = robots_json["user-agent"][my_agent]["allow"]
    except KeyError as e:
        myprint(f"Exception: KeyError {e}")
        allow = "/"     
    try:
        disallow = robots_json["user-agent"][my_agent]["disallow"]
    except KeyError as e:
        myprint(f"Exception: KeyError {e}")
        disallow = None
    try:
        craw_delay = robots_json["user-agent"][my_agent]["crawl-delay"]
    except KeyError as e:
        myprint(f"Exception: KeyError {e}")
        craw_delay = 0
    try:
        sitemap = robots_json["__global__"]["sitemap"]
    except KeyError as e:
        myprint(f"Exception: KeyError {e}")
        sitemap = None
                
    return craw_delay, sitemap, allow, disallow
    
    
    
    
    
    
    
    
    
def main():
    if len(sys.argv) < 2:
        print("Usage: python <programm> <input.yaml> ")
        print("Example:")
        print("  python response_bot.py config.yaml")   
        sys.exit(1)

    file = sys.argv[1]

    with open(file, "r") as f:
        yam = yaml.safe_load(f)
        
    
    db_client = yam["db"]["client"]
    client = MongoClient(db_client)
    db = client["crawler"]
    
    global current_doc_id 
    current_doc_id = init_doc_counter(db)
    
    target_numb = 0
    
    for target, domen in zip(yam["logic"]["target"], yam["logic"]["domen"]):
        target_numb += 1
        myprint(f"Target {target_numb}: {target}")
        myprint(f"Domen {target_numb}: {domen}")


        robots_json = parse_robots_directives(domen) 
        myprint(robots_json)

        if robots_json is not None:
            
     
            craw_delay, sitemap, allow, disallow = get_robots_args(robots_json, HEADERS["User-Agent"])
            
            if not sitemap:
                myprint(f"Sitemap не найден для {domen}, пропускаем")
                continue 
    
            if craw_delay == 0:
                craw_delay = 0.3
            start_url = sitemap
            try:
                out_path = yam["logic"]["output_file"]
            except:
                out_path = "output_file.txt"
            
            try:
                limit = int(yam["logic"]["limit"])
            except:
                limit = 1_000_000

            print(f"Start:  {start_url}")
            print(f"Output: {out_path}")
            print(f"Limit:  {limit}")
            print()

            t0 = time.time()
            
            
            


            with open(out_path, "w", encoding="utf-8") as out:
                crawl_sitemap(start_url, out, db, limit=limit, delay=craw_delay)

            elapsed = time.time() - t0
            print()
            print("=" * 60)
            print(f"Готово за {elapsed:.1f} сек")
            print(f"Файлов обработано: {stats['files_ok']} (ошибок: {stats['files_failed']})")
            print(f"URL собрано:       {stats['urls_collected']}")
            print(f"Записано в:        {out_path}")
        else:
            
            
            
            
                
            
        
                myprint("Selenium case")
                driver = webdriver.Chrome(service=service, options=options)

                # 1. Сначала включаем Network
                driver.execute_cdp_cmd("Network.enable", {})

                # 2. Потом задаем заголовки
                driver.execute_cdp_cmd("Network.setExtraHTTPHeaders", {
                    "headers": HEADERS
                })
                
                driver.execute_cdp_cmd("Page.addScriptToEvaluateOnNewDocument", {
                    "source": """
                        Object.defineProperty(navigator, 'webdriver', {get: () => undefined});
                    """
                })
                
                try:
                    
                    
                    
                    
                        
                    driver.set_page_load_timeout(page_load_timeout)
                    try:
                        driver.get(target)

                    except Exception as e:
                        myprint(f"Unknown Exception: {e}")
                        continue
                    
                    myprint("Prestarting Collect")
                    chunk = scroll_and_collect(
                        driver,
                        db, 
                        link_selector=yam["logic"]["el_signature"],
                        step_px=600,          # сколько пикселей за раз
                        pause= 1.0,          # пауза между скроллами
                        max_steps= 10000000,        # предохранитель от бесконечности
                        domen= domen,            # для фильтрации чужих ссылок
                        max_urls=1000001,
                        max_scroll = yam["logic"]["scroll_to_the_end_true"],
                    )
                    
                    myprint(chunk)
                    with open("output.txt", "w", encoding="utf-8") as f:
                        for url in chunk:
                            f.write(url + "\n")
                        
                        
                finally:
                    driver.quit()
                
                
                
                
                
                
                
                
                
                
                # end of selenium mode








if __name__ == "__main__":
    main()
    
    
    
    
    
    
    
    
    








    

    

