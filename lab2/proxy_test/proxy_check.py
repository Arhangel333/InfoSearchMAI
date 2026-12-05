import requests

proxy = "http://87.76.1.80:8080"  # скопированный IP:порт
proxies = {"http": proxy, "https": proxy}

response = requests.get("https://httpbin.org/ip", proxies=proxies, timeout=10)
print(response.json())  # покажет IP прокси