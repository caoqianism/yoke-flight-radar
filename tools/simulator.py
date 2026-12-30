"""A synthetic aircraft.json endpoint for testing a Yoke on a trusted LAN."""
import argparse
from http.server import BaseHTTPRequestHandler, HTTPServer
import json
import math
import time


def sample(t):
    rows = []
    for i in range(8):
        a = t / (55 + 20*i) + i*2
        r = 4 + i*5
        rows.append(dict(hex=f"{i+1:06x}", flight=f"DEMO{i+1}", t="A321",
                         lat=r * math.cos(a)/111.2, lon=r * math.sin(a)/111.2,
                         track=(math.degrees(a)+90) % 360, gs=3600*r/(55+20*i)/1.852,
                         alt_baro=5000+3000*i, seen_pos=0))
    return dict(simulation=True, now=t, aircraft=rows)


class Feed(BaseHTTPRequestHandler):
    def do_GET(self):
        if self.path != "/data/aircraft.json":
            self.send_error(404)
            return
        body = json.dumps(sample(time.time())).encode()
        self.send_response(200)
        self.send_header("Content-Type", "application/json")
        self.send_header("Content-Length", str(len(body)))
        self.end_headers()
        self.wfile.write(body)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--bind", default="127.0.0.1")
    parser.add_argument("--port", type=int, default=8080)
    args = parser.parse_args()
    HTTPServer((args.bind, args.port), Feed).serve_forever()
