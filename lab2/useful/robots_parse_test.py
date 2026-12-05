
from main_crawler_bot import parse_robots_directives, get_robots_args
import yaml

file = "config.yaml"
with open(file, "r") as f:
        yam = yaml.safe_load(f)

HEADERS = {
    "User-Agent": "MaiSitemapParser/1.0 (+https://github.com/yourname; contact@example.com)",
    "Accept": "application/xml, text/xml, */*",
}  
        
domen = yam["logic"]["domen"]
#domen = "https://news.ycombinator.com"

robots_json = parse_robots_directives(domen)       
craw_delay, sitemap, allow, disallow = get_robots_args(robots_json, HEADERS["User-Agent"])
print(craw_delay)
print(sitemap)
print(allow)
print(disallow)