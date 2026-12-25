#!/usr/bin/env python3
"""Faux cube pour développer l'interface web sans matériel.

  python tools/mock_server.py [port]      puis ouvrir http://localhost:8080

Sert data/www et simule l'API du firmware (en mémoire). Pas de websocket : l'interface
bascule alors sur /api/status et /api/preview, comme avec le vrai cube si le websocket échoue.
"""
import json
import math
import os
import random
import sys
import time
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer

ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "data", "www")
T0 = time.time()

CONFIG = {
    "mapping": {"boards": [{"quad": q, "rot": 0, "outA": i, "outB": i + 4, "mirror": False, "chain": True}
                           for i, q in enumerate(["RL", "RR", "FL", "FR"])],
                "strandStartsBottom": True, "flipX": False, "flipY": False, "flipZ": False, "rotateZ": 0},
    "pins": {"led": [16, 17, 18, 19, 23, 25, 26, 27], "wr": 4, "dc": 13, "micSck": 32, "micWs": 33, "micSd": 35, "sda": 21, "scl": 22},
    "led": {"brightness": 64, "maxCurrentA": 30, "fps": 60, "gamma": 2.2, "colorOrder": "GRB", "swapPairs": False},
    "audio": {"gain": 1, "agc": True, "beatSensitivity": 1.5, "smoothing": 0.6},
    "imu": {"axisMap": "+x+y+z", "shakeThreshold": 1.5, "shakeAction": "next"},
    "startup": "plasma", "hostname": "ledcube",
    "playlist": {"enabled": False, "shuffle": False, "items": []},
}
PARAMS = {
    "plasma": [{"name": "vitesse", "type": "float", "min": 0, "max": 5, "def": 1},
               {"name": "echelle", "type": "float", "min": 0.2, "max": 3, "def": 1},
               {"name": "saturation", "type": "float", "min": 0, "max": 1, "def": 1}],
    "rain": [{"name": "vitesse", "type": "float", "min": 0.2, "max": 5, "def": 1},
             {"name": "densite", "type": "float", "min": 0, "max": 1, "def": 0.3},
             {"name": "couleur", "type": "color", "min": 0, "max": 16777215, "def": 0x3080FF},
             {"name": "trainee", "type": "float", "min": 0, "max": 1, "def": 0.6}],
    "test": [{"name": "mode", "type": "choice", "min": 0, "max": 2, "def": 0, "choices": ["lanes", "planes", "origin"]},
             {"name": "vitesse", "type": "float", "min": 0.2, "max": 5, "def": 1}],
    "spectrum": [{"name": "pics", "type": "bool", "min": 0, "max": 1, "def": 1}],
}
FILES = {"scripts": {"vagues.lua": b"function voxel(x,y,z,t) return x*25,0,0 end\n"}, "frames": {}, "www": {}}
STATE = {"anim": "plasma", "values": {}, "error": "", "raw": None}


def anim_list():
    native = ["rainbow", "plasma", "rain", "beat_sphere", "spectrum", "sand", "fireworks", "test"]
    lst = [{"id": a, "kind": "native"} for a in native]
    lst += [{"id": "lua/" + n[:-4], "kind": "lua"} for n in FILES["scripts"] if n.endswith(".lua")]
    lst += [{"id": "frames/" + n[:-5], "kind": "frames"} for n in FILES["frames"] if n.endswith(".cube")]
    return lst


def select(anim, params=None):
    STATE["anim"] = anim
    STATE["values"] = {p["name"]: p["def"] for p in PARAMS.get(anim, [])}
    STATE["values"].update(params or {})
    STATE["error"] = ""


def preview_frame():
    t = time.time() - T0
    out = bytearray(3000)
    for z in range(10):
        for y in range(10):
            for x in range(10):
                v = math.sin(x * 0.5 + t) + math.sin(y * 0.4 - t * 1.3) + math.sin((x + y + z) * 0.3 + t * 0.7)
                if v > 0.6:
                    i = (x + 10 * y + 100 * z) * 3
                    h = (v / 6 + t * 0.05) % 1
                    out[i] = int(127 + 127 * math.sin(6.28 * h))
                    out[i + 1] = int(127 + 127 * math.sin(6.28 * h + 2.1))
                    out[i + 2] = int(127 + 127 * math.sin(6.28 * h + 4.2))
    return bytes(out)


def merge(dst, src):
    for k, v in src.items():
        if isinstance(v, dict) and isinstance(dst.get(k), dict):
            merge(dst[k], v)
        else:
            dst[k] = v


class Handler(BaseHTTPRequestHandler):
    def log_message(self, fmt, *args):
        if "/api/status" not in self.path and "/api/preview" not in self.path:
            sys.stderr.write("%s %s\n" % (self.command, self.path))

    def send(self, code, body, ctype="application/json"):
        if isinstance(body, (dict, list)):
            body = json.dumps(body).encode()
        elif isinstance(body, str):
            body = body.encode()
        self.send_response(code)
        self.send_header("Content-Type", ctype)
        self.send_header("Content-Length", str(len(body)))
        self.end_headers()
        self.wfile.write(body)

    def body(self):
        n = int(self.headers.get("Content-Length") or 0)
        return self.rfile.read(n) if n else b""

    def jbody(self):
        return json.loads(self.body() or b"{}")

    def do_GET(self):
        p = self.path.split("?")[0]
        if p == "/api/config":
            return self.send(200, CONFIG)
        if p == "/api/animations":
            return self.send(200, {"current": STATE["anim"], "list": anim_list(),
                                   "params": PARAMS.get(STATE["anim"], []), "values": STATE["values"]})
        if p == "/api/status":
            t = time.time() - T0
            return self.send(200, {"anim": STATE["anim"], "fps": 60, "mA": 4200 + int(800 * math.sin(t)),
                                   "level": abs(math.sin(t * 2)) * 0.8,
                                   "bands": [round(random.random() * (1 - i / 20), 2) for i in range(16)],
                                   "beat": (t % 0.5) < 0.1, "mic": True, "g": [round(0.2 * math.sin(t), 2), 0, -0.98],
                                   "shake": 3, "temp": 27.5, "imu": True, "error": STATE["error"],
                                   "playlist": CONFIG["playlist"]["enabled"]})
        if p == "/api/state":
            return self.send(200, {"anim": STATE["anim"], "fps": 60, "currentmA": 4200,
                                   "brightness": CONFIG["led"]["brightness"], "playlist": False, "error": STATE["error"]})
        if p == "/api/preview":
            return self.send(200, preview_frame(), "application/octet-stream")
        if p == "/api/info":
            return self.send(200, {"version": "mock", "build": "maintenant", "idf": "v6.1.1", "flashSize": 4194304,
                                   "freeHeap": 150000, "minFreeHeap": 120000, "fsTotal": 983040, "fsUsed": 20480,
                                   "imu": "mpu6050", "mic": "ok", "bootCount": 7, "resetReason": "alimentation"})
        if p == "/api/wifi":
            return self.send(200, {"connected": True, "ssid": "Maison", "ip": "192.168.1.42", "rssi": -55, "ap": False, "apSsid": ""})
        if p.startswith("/api/files/"):
            parts = p[len("/api/files/"):].split("/", 1)
            d = parts[0]
            if d not in FILES:
                return self.send(404, {"error": "dossier inconnu"})
            if len(parts) == 1 or not parts[1]:
                return self.send(200, {"files": [{"name": n, "size": len(b)} for n, b in FILES[d].items()],
                                       "free": 900000, "total": 983040})
            if parts[1] not in FILES[d]:
                return self.send(404, {"error": "fichier absent"})
            return self.send(200, FILES[d][parts[1]], "application/octet-stream")
        if p == "/ws":
            return self.send(404, "pas de websocket dans le mock", "text/plain")
        rel = "index.html" if p == "/" else p.lstrip("/")
        path = os.path.normpath(os.path.join(ROOT, rel))
        if not path.startswith(os.path.normpath(ROOT)) or not os.path.isfile(path):
            return self.send(404, "introuvable", "text/plain")
        ctype = {"html": "text/html; charset=utf-8", "js": "application/javascript", "css": "text/css"}.get(rel.rsplit(".", 1)[-1], "application/octet-stream")
        with open(path, "rb") as f:
            return self.send(200, f.read(), ctype)

    def do_POST(self):
        p = self.path.split("?")[0]
        if p == "/api/config":
            merge(CONFIG, self.jbody())
            return self.send(200, CONFIG)
        if p == "/api/animation":
            b = self.jbody()
            if b.get("id") not in [a["id"] for a in anim_list()]:
                return self.send(404, {"error": "animation inconnue : %s" % b.get("id")})
            select(b["id"], b.get("params"))
            return self.send(200, {"ok": True})
        if p == "/api/params":
            STATE["values"].update(self.jbody())
            return self.send(200, {"ok": True})
        if p == "/api/lua/run":
            src = self.body().decode("utf-8", "replace")
            if "voxel" not in src and "frame" not in src:
                return self.send(200, {"ok": False, "error": "le script doit définir frame(t, dt) ou voxel(x, y, z, t)"})
            select("lua/_essai")
            return self.send(200, {"ok": True})
        if p == "/api/test":
            STATE["raw"] = self.jbody()
            return self.send(200, {"ok": True})
        if p in ("/api/wifi", "/api/reboot", "/api/ota"):
            self.body()
            return self.send(200, {"ok": True, "reboot": True})
        return self.send(404, {"error": "route inconnue"})

    def do_PUT(self):
        p = self.path.split("?")[0]
        parts = p[len("/api/files/"):].split("/", 1) if p.startswith("/api/files/") else []
        if len(parts) != 2 or parts[0] not in FILES:
            return self.send(400, {"error": "chemin invalide"})
        FILES[parts[0]][parts[1]] = self.body()
        return self.send(200, {"ok": True})

    def do_DELETE(self):
        p = self.path.split("?")[0]
        parts = p[len("/api/files/"):].split("/", 1) if p.startswith("/api/files/") else []
        if len(parts) != 2 or parts[1] not in FILES.get(parts[0], {}):
            return self.send(404, {"error": "fichier absent"})
        del FILES[parts[0]][parts[1]]
        return self.send(200, {"ok": True})


if __name__ == "__main__":
    port = int(sys.argv[1]) if len(sys.argv) > 1 else 8080
    print("Faux cube sur http://localhost:%d" % port)
    ThreadingHTTPServer(("127.0.0.1", port), Handler).serve_forever()
