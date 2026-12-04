import json
import os
import time
import uuid
from collections import Counter

import pika
import redis
from fastapi import FastAPI, HTTPException
from pydantic import BaseModel, Field

RABBIT_HOST = os.getenv("RABBIT_HOST", "rabbitmq")
REDIS_HOST = os.getenv("REDIS_HOST", "redis")
QUEUE = "athlete_tasks"

app = FastAPI(title="Biathlon race simulator")
r = redis.Redis(host=REDIS_HOST, decode_responses=True)

NAMES = ["Бё", "Фуркад", "Йоханнес", "Самуэльссон", "Резцов", "Логинов",
         "Эдер", "Фийон Майе", "Лесер", "Донхаузер", "Дейл", "Лагрейд"]


class RaceRequest(BaseModel):
    athletes: int = Field(20, ge=1, le=500, description="Число спортсменов")
    race_type: str = Field("sprint", pattern="^(sprint|individual)$")


def publish(messages):
    for attempt in range(10):
        try:
            conn = pika.BlockingConnection(pika.ConnectionParameters(RABBIT_HOST))
            break
        except pika.exceptions.AMQPConnectionError:
            time.sleep(2)
    else:
        raise HTTPException(503, "Брокер недоступен")
    ch = conn.channel()
    ch.queue_declare(queue=QUEUE, durable=True)
    for m in messages:
        ch.basic_publish(
            exchange="",
            routing_key=QUEUE,
            body=json.dumps(m),
            properties=pika.BasicProperties(delivery_mode=2),
        )
    conn.close()


@app.post("/races")
def create_race(req: RaceRequest):
    race_id = uuid.uuid4().hex[:8]
    r.hset(f"race:{race_id}", mapping={"total": req.athletes, "type": req.race_type})
    tasks = [
        {
            "race_id": race_id,
            "race_type": req.race_type,
            "bib": i + 1,
            "name": f"{NAMES[i % len(NAMES)]} #{i + 1}",
        }
        for i in range(req.athletes)
    ]
    publish(tasks)
    return {"race_id": race_id, "athletes": req.athletes}


@app.get("/races/{race_id}")
def get_race(race_id: str):
    meta = r.hgetall(f"race:{race_id}")
    if not meta:
        raise HTTPException(404, "Гонка не найдена")
    raw = r.lrange(f"race:{race_id}:results", 0, -1)
    results = sorted((json.loads(x) for x in raw), key=lambda x: x["total_time"])
    for place, row in enumerate(results, 1):
        row["place"] = place
    total = int(meta["total"])
    return {
        "race_id": race_id,
        "type": meta["type"],
        "finished": len(results),
        "total": total,
        "done": len(results) == total,
        "results": results,
        "load_by_worker": dict(Counter(x["worker"] for x in results)),
    }


@app.get("/health")
def health():
    return {"status": "ok"}
