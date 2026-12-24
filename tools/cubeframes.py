#!/usr/bin/env python3
"""Outil PC du cube LED 10x10x10.

Générer des animations pré-enregistrées (.cube), les envoyer au cube, mettre à jour le firmware.

  python tools/cubeframes.py demo vague.cube
  python tools/cubeframes.py upload --host ledcube.local vague.cube data/scripts/vagues.lua
  python tools/cubeframes.py ota --host ledcube.local .pio/build/esp32/firmware.bin
  python tools/cubeframes.py push-www --host ledcube.local

Utilisation comme bibliothèque :

  import numpy as np, cubeframes as cf
  frames = cf.from_function(lambda x, y, z, t: (x * 25, y * 25, z * 25), n_frames=60, frame_ms=50)
  cf.write_cube("degrade.cube", frames, frame_ms=50)

Les tableaux de frames ont la forme (n, 10, 10, 10, 3), indexés [frame, z, y, x, canal] :
x gauche→droite, y avant→arrière, z bas→haut, canaux RGB 0..255.
"""
import argparse
import colorsys
import gzip
import math
import os
import struct
import sys
import urllib.error
import urllib.request

import numpy as np

MAGIC = b"CUBE"
VERSION = 1
N = 10
FRAME_BYTES = N * N * N * 3


def write_cube(path, frames, frame_ms, loop=True):
    """Écrit un fichier .cube. frames : tableau (n, 10, 10, 10, 3) indexé [z, y, x]."""
    frames = np.asarray(frames)
    if frames.ndim != 5 or frames.shape[1:] != (N, N, N, 3) or frames.shape[0] < 1:
        raise ValueError("forme attendue (n, 10, 10, 10, 3), reçu %s" % (frames.shape,))
    if not 1 <= int(frame_ms) <= 65535:
        raise ValueError("frame_ms doit être entre 1 et 65535")
    data = np.clip(frames, 0, 255).astype(np.uint8)
    header = MAGIC + struct.pack("<BBHIHH", VERSION, 1 if loop else 0, 0, data.shape[0], int(frame_ms), 0)
    with open(path, "wb") as f:
        f.write(header)
        # [z, y, x, c] contigu = ordre vidx x + 10y + 100z
        f.write(np.ascontiguousarray(data).tobytes())


def read_cube(path):
    """Lit un .cube → (frames (n,10,10,10,3) uint8, frame_ms, loop)."""
    with open(path, "rb") as f:
        data = f.read()
    if len(data) < 16 or data[:4] != MAGIC:
        raise ValueError("ce n'est pas un fichier .cube")
    version, flags, _, count, frame_ms, _ = struct.unpack("<BBHIHH", data[4:16])
    if version != VERSION:
        raise ValueError("version non gérée : %d" % version)
    if count == 0 or len(data) - 16 != count * FRAME_BYTES:
        raise ValueError("taille incohérente (fichier tronqué ?)")
    frames = np.frombuffer(data[16:], dtype=np.uint8).reshape(count, N, N, N, 3).copy()
    return frames, frame_ms, bool(flags & 1)


def from_function(fn, n_frames, frame_ms):
    """Construit des frames à partir de fn(x, y, z, t) → (r, g, b), t en secondes."""
    frames = np.zeros((n_frames, N, N, N, 3), dtype=np.uint8)
    for i in range(n_frames):
        t = i * frame_ms / 1000.0
        for z in range(N):
            for y in range(N):
                for x in range(N):
                    frames[i, z, y, x] = np.clip(fn(x, y, z, t), 0, 255)
    return frames


def demo_frames():
    """Vague arc-en-ciel, 120 frames à 40 ms."""
    def fn(x, y, z, t):
        h = 4.5 + 3 * math.sin(x * 0.6 + t * 3) * math.cos(y * 0.5 + t * 2)
        d = abs(z - h)
        if d > 1.5:
            return (0, 0, 0)
        r, g, b = colorsys.hsv_to_rgb(((x + y) / 20 + t * 0.1) % 1.0, 1, 1 - d / 1.5)
        return (r * 255, g * 255, b * 255)
    return from_function(fn, 120, 40)


def target_dir(filename):
    ext = os.path.splitext(filename)[1].lower()
    if ext == ".cube":
        return "frames"
    if ext == ".lua":
        return "scripts"
    return "www"


def http(method, url, data=None, content_type="application/octet-stream"):
    req = urllib.request.Request(url, data=data, method=method, headers={"Content-Type": content_type})
    try:
        with urllib.request.urlopen(req, timeout=120) as r:
            return r.status, r.read().decode("utf-8", "replace")
    except urllib.error.HTTPError as e:
        return e.code, e.read().decode("utf-8", "replace")


def upload(host, path, directory=None):
    name = os.path.basename(path)
    directory = directory or target_dir(name)
    with open(path, "rb") as f:
        status, body = http("PUT", "http://%s/api/files/%s/%s" % (host, directory, name), f.read())
    print("%s → %s : %d %s" % (name, directory, status, body))
    return status == 200


def main(argv=None):
    ap = argparse.ArgumentParser(description="Outil PC du cube LED 10x10x10")
    sub = ap.add_subparsers(dest="cmd", required=True)
    d = sub.add_parser("demo", help="génère une animation de démonstration")
    d.add_argument("out")
    u = sub.add_parser("upload", help="envoie des fichiers (.cube → frames, .lua → scripts, autres → www)")
    u.add_argument("--host", default="ledcube.local")
    u.add_argument("files", nargs="+")
    o = sub.add_parser("ota", help="met à jour le firmware")
    o.add_argument("--host", default="ledcube.local")
    o.add_argument("firmware")
    w = sub.add_parser("push-www", help="envoie l'interface web (data/www, gzippée) dans le cube")
    w.add_argument("--host", default="ledcube.local")
    args = ap.parse_args(argv)

    if args.cmd == "demo":
        write_cube(args.out, demo_frames(), 40)
        print("écrit", args.out)
        return 0
    if args.cmd == "upload":
        return 0 if all(upload(args.host, f) for f in args.files) else 1
    if args.cmd == "ota":
        with open(args.firmware, "rb") as f:
            status, body = http("POST", "http://%s/api/ota" % args.host, f.read())
        print(status, body)
        return 0 if status == 200 else 1
    if args.cmd == "push-www":
        root = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "data", "www")
        ok = True
        for name in sorted(os.listdir(root)):
            with open(os.path.join(root, name), "rb") as f:
                gz = gzip.compress(f.read(), mtime=0)
            status, body = http("PUT", "http://%s/api/files/www/%s.gz" % (args.host, name), gz)
            print("%s.gz : %d %s" % (name, status, body))
            ok = ok and status == 200
        return 0 if ok else 1
    return 1


if __name__ == "__main__":
    sys.exit(main())
