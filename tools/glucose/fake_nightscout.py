#!/usr/bin/env python3
"""A stand-in for a Gluroo Global Connect (Nightscout API v1) link, serving made-up data, for testing the glucose
screen without anyone's real data.

    python3 tools/glucose/fake_nightscout.py [--port 8080] [--stale-minutes 0] [--level 140]

Then point a device at it until its next restart by typing on its serial port:

    uhttp://<this computer's address>:8080

Serves /api/v1/entries/sgv.json (a reading every 5 minutes, with find[date][$gte]/[$lt] and count),
/api/v1/treatments.json (meals, boluses and temp basals for the last 30 days) and /api/v1/devicestatus.json
(Gluroo-style IOB and COB). --stale-minutes holds back the newest readings, to test the stale rules.
"""
import argparse
import json
import math
import time
from datetime import datetime, timezone
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from urllib.parse import parse_qs, urlparse

ARGS = None
DAY = 86400


def bg_at(t):
    """A made-up but plausible curve: a daily rhythm plus a bump after each meal."""
    local = (t % DAY) / 3600.0
    v = ARGS.level + 18 * math.sin((local - 4) / 24 * 2 * math.pi)
    for meal_hour, size in ((7.5, 55), (12.5, 70), (18.5, 80)):
        dt = local - meal_hour
        if 0 < dt < 4:
            v += size * math.sin(dt / 4 * math.pi) * math.exp(-dt / 2.5)
    v += 4 * math.sin(t / 1700.0)
    return max(40, min(400, int(round(v))))


def direction(t):
    d = bg_at(t) - bg_at(t - 900)  # change over 15 minutes
    for limit, name in ((-30, "DoubleDown"), (-15, "SingleDown"), (-6, "FortyFiveDown"), (6, "Flat"),
                        (15, "FortyFiveUp"), (30, "SingleUp")):
        if d < limit:
            return name
    return "DoubleUp"


def latest_reading_time():
    now = int(time.time()) - ARGS.stale_minutes * 60
    return now - now % 300 - 60  # a reading a minute past each 5-minute mark


def entries(q):
    count = int(q.get("count", ["10"])[0])
    gte = q.get("find[date][$gte]")
    lt = q.get("find[date][$lt]")
    end = latest_reading_time()
    if lt:
        end = min(end, int(float(lt[0]) / 1000) - 1)
        end -= (end + 60) % 300
    start = int(float(gte[0]) / 1000) if gte else 0
    out = []
    t = end
    while len(out) < count and t >= start and t > time.time() - 31 * DAY:
        out.append({"sgv": bg_at(t), "date": t * 1000, "direction": direction(t), "type": "sgv"})
        t -= 300
    return out


def iso(t):
    return datetime.fromtimestamp(t, timezone.utc).strftime("%Y-%m-%dT%H:%M:%S.000Z")


def parse_iso(s):
    return int(datetime.strptime(s[:19], "%Y-%m-%dT%H:%M:%S").replace(tzinfo=timezone.utc).timestamp())


def treatments(q):
    since = parse_iso(q["find[created_at][$gte]"][0]) if "find[created_at][$gte]" in q else int(time.time()) - DAY
    until = parse_iso(q["find[created_at][$lt]"][0]) if "find[created_at][$lt]" in q else int(time.time())
    out = []
    day0 = since - since % DAY
    for day in range(day0, until + DAY, DAY):
        for meal_hour, carbs, units, food in ((7.5, 30, 3.0, "toast"), (12.5, 45, 4.5, "sandwich"),
                                              (18.5, 60, 6.0, "pasta")):
            t = day + int(meal_hour * 3600)
            if since <= t < until and t < time.time():
                out.append({"created_at": iso(t), "carbs": carbs, "eventType": "Meal Bolus", "foodType": food})
                out.append({"created_at": iso(t - 600), "insulin": units, "eventType": "Bolus"})
        for h in range(0, 24):
            t = day + h * 3600
            if since <= t < until and t < time.time():
                rate = 1.0 + 0.4 * math.sin(h / 24 * 2 * math.pi)
                out.append({"created_at": iso(t), "eventType": "Temp Basal", "absolute": round(rate, 2),
                            "duration": 60})
    out.sort(key=lambda x: x["created_at"], reverse=True)
    return out


def devicestatus(_q):
    return [{"glurooIob": 1.35, "glurooCob": 12, "created_at": iso(int(time.time()))}]


class Handler(BaseHTTPRequestHandler):
    def do_GET(self):
        u = urlparse(self.path)
        q = parse_qs(u.query)
        routes = {"/api/v1/entries/sgv.json": entries, "/api/v1/treatments.json": treatments,
                  "/api/v1/devicestatus.json": devicestatus}
        if u.path not in routes:
            self.send_response(404)
            self.end_headers()
            return
        body = json.dumps(routes[u.path](q)).encode()
        self.send_response(200)
        self.send_header("Content-Type", "application/json")
        self.send_header("Content-Length", str(len(body)))
        self.end_headers()
        self.wfile.write(body)

    def log_message(self, fmt, *a):
        print("%s %s" % (self.address_string(), fmt % a), flush=True)


def main():
    global ARGS
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--port", type=int, default=8080)
    ap.add_argument("--stale-minutes", type=int, default=0, help="hold back the newest readings this long")
    ap.add_argument("--level", type=int, default=140, help="the curve's average, mg/dL")
    ARGS = ap.parse_args()
    print(f"fake Nightscout on port {ARGS.port}", flush=True)
    ThreadingHTTPServer(("", ARGS.port), Handler).serve_forever()


if __name__ == "__main__":
    main()
