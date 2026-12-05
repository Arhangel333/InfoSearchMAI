import requests
import sys

with open(sys.argv[1], "r") as f:
    for line in f:
        line = line.strip().replace("\n", "")
        
        if line:
            print(line)
    
            proxy = "http://" + line
            proxies = {"http": proxy, "https": proxy}
            try:
                response = requests.get("https://httpbin.org/ip", proxies=proxies, timeout=15)
                print(response.json())  # покажет IP прокси
                with open("working_proxy.txt", "a") as out:
                    out.write(proxy)
                    out.write("\n")
            except Exception as e:
                print(e)
                continue