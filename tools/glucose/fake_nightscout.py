#!/usr/bin/env python3
"""A stand-in for a Gluroo Global Connect (Nightscout API v1) link, serving made-up data, for testing the glucose
screen without anyone's real data.

    python3 tools/glucose/fake_nightscout.py [--port 8080] [--stale-minutes 0] [--level 140] [--last-meal-ago 70]
        [--carb-ratio 10] [--basal 1.0]

Then point a device at it until its next restart by typing on its serial port:

    uhttp://<this computer's address>:8080

Serves /api/v1/entries/sgv.json (a reading every 5 minutes, with find[date][$gte]/[$lt] and count),
/api/v1/treatments.json (meals, boluses and temp basals for the last 30 days) and /api/v1/devicestatus.json
(Gluroo-style IOB and COB). --stale-minutes holds back the newest readings, to test the stale rules.
--last-meal-ago moves the made-up day so its latest meal was that many minutes ago (for screenshots: meals,
boluses and their labels on the graph); without it the meals are at fixed UTC hours. --carb-ratio sizes the
boluses (grams per unit) and --basal the temp basal rate (u/hr); match the device's carb ratio and basal
schedule, or its forecast counts the difference as insulin missing or extra.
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
SHIFT = 0  # seconds the made-up day is moved by (--last-meal-ago)
# (hour of the made-up day, carbs g, unused, food, BG bump mg/dL); boluses are carbs / --carb-ratio
MEALS = ((7.5, 30, 3.0, "toast", 55), (12.5, 45, 4.5, "sandwich", 70), (15.5, 20, 2.0, "apple", 35),
         (18.5, 60, 6.0, "pasta", 80))


def bg_at(t):
    """A made-up but plausible curve: a daily rhythm plus a bump after each meal."""
    local = ((t + SHIFT) % DAY) / 3600.0
    v = ARGS.level + 18 * math.sin((local - 4) / 24 * 2 * math.pi)
    for meal_hour, _, _, _, size in MEALS:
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
    day0 = since - since % DAY - DAY
    for day in range(day0, until + DAY, DAY):
        for meal_hour, carbs, _, food, _ in MEALS:
            units = round(carbs / ARGS.carb_ratio, 1)
            t = day + int(meal_hour * 3600) - SHIFT
            if since <= t < until and t < time.time():
                out.append({"created_at": iso(t), "carbs": carbs, "eventType": "Meal Bolus", "foodType": food})
                out.append({"created_at": iso(t - 600), "insulin": units, "eventType": "Bolus"})
        for h in range(0, 24):
            t = day + h * 3600
            if since <= t < until and t < time.time():
                rate = ARGS.basal + 0.1 * math.sin(h / 24 * 2 * math.pi)
                out.append({"created_at": iso(t), "eventType": "Temp Basal", "absolute": round(rate, 2),
                            "duration": 60})
    out.sort(key=lambda x: x["created_at"], reverse=True)
    return out


def devicestatus(_q):
    # IOB follows the made-up boluses (gone after 4 h), on top of a little from the basal.
    now = int(time.time())
    iob = 0.3
    for x in treatments({"find[created_at][$gte]": [iso(now - 4 * 3600)]}):
        if "insulin" in x:
            left = 1 - (now - parse_iso(x["created_at"])) / (4 * 3600)
            iob += x["insulin"] * max(0.0, left)
    return [{"glurooIob": round(iob, 2), "glurooCob": 12, "created_at": iso(now)}]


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
    ap.add_argument("--basal", type=float, default=1.0, help="temp basal rate, u/hr (about the device's schedule)")
    ap.add_argument("--carb-ratio", type=float, default=10, help="grams per unit, for the bolus sizes")
    ap.add_argument("--last-meal-ago", type=int, default=None, help="minutes since the latest meal")
    ARGS = ap.parse_args()
    if ARGS.last_meal_ago is not None:
        global SHIFT
        meal_at = int(time.time()) - ARGS.last_meal_ago * 60
        SHIFT = (int(MEALS[-1][0] * 3600) - meal_at % DAY) % DAY
    print(f"fake Nightscout on port {ARGS.port}", flush=True)
    ThreadingHTTPServer(("", ARGS.port), Handler).serve_forever()


if __name__ == "__main__":
    main()
