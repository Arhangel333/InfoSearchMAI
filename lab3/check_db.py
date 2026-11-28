from pymongo import MongoClient


client = MongoClient("mongodb://localhost:27017/")
db = client["crawler"]


doc = db.documents.find_one({"doc_id": 1})
print(doc.get("text"))
