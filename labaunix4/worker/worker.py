import json
import os
import random
import socket
import time

import pika
import redis

RABBIT_HOST = os.getenv("RABBIT_HOST", "rabbitmq")
REDIS_HOST = os.getenv("REDIS_HOST", "redis")
QUEUE = "athlete_tasks"
HOSTNAME = socket.gethostname()

r = redis.Redis(host=REDIS_HOST, decode_responses=True)

RACES = {
    "sprint": (2, 25, 1450),
    "individual": (4, 60, 2900),
}


def simulate(task):
    shootings, penalty, base = RACES[task["race_type"]]
    ski_skill = random.gauss(0, 40)
    accuracy = random.uniform(0.7, 0.97)
    misses = [sum(random.random() > accuracy for _ in range(5)) for _ in range(shootings)]
    ski_time = base + ski_skill + random.uniform(-15, 15)
    total = ski_time + sum(misses) * penalty
    time.sleep(random.uniform(0.5, 1.5))
    return {
        "bib": task["bib"],
        "name": task["name"],
        "ski_time": round(ski_time, 1),
        "misses": misses,
        "total_time": round(total, 1),
        "worker": HOSTNAME,
    }


def on_message(ch, method, properties, body):
    task = json.loads(body)
    result = simulate(task)
    r.rpush(f"race:{task['race_id']}:results", json.dumps(result, ensure_ascii=False))
    print(f"[{HOSTNAME}] race={task['race_id']} {result['name']} -> {result['total_time']}s", flush=True)
    ch.basic_ack(delivery_tag=method.delivery_tag)


def main():
    while True:
        try:
            conn = pika.BlockingConnection(pika.ConnectionParameters(RABBIT_HOST, heartbeat=60))
            break
        except pika.exceptions.AMQPConnectionError:
            print("Ожидание брокера...", flush=True)
            time.sleep(3)
    ch = conn.channel()
    ch.queue_declare(queue=QUEUE, durable=True)
    ch.basic_qos(prefetch_count=1)
    ch.basic_consume(queue=QUEUE, on_message_callback=on_message)
    print(f"[{HOSTNAME}] worker started", flush=True)
    ch.start_consuming()


if __name__ == "__main__":
    main()
