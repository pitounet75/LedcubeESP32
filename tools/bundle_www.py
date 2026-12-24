# Script PlatformIO (pre) : assemble data/www en une seule page (CSS et JS inlinés),
# la compresse en gzip dans src/www_embedded/index.html.gz, embarquée dans le firmware.
# Utilisable aussi seul : python tools/bundle_www.py
import gzip
import os
import re

try:
    Import("env")  # noqa: F821  (fourni par PlatformIO)
    ROOT = env["PROJECT_DIR"]  # noqa: F821
except NameError:
    ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))

SRC = os.path.join(ROOT, "data", "www")
OUT = os.path.join(ROOT, "src", "www_embedded", "index.html.gz")


def read(name):
    with open(os.path.join(SRC, name), encoding="utf-8") as f:
        return f.read()


def bundle():
    html = read("index.html")
    html = re.sub(r'<link rel="stylesheet" href="([^"]+)">',
                  lambda m: "<style>\n" + read(m.group(1)) + "\n</style>", html)
    html = re.sub(r'<script src="([^"]+)"></script>',
                  lambda m: "<script>\n" + read(m.group(1)) + "\n</script>", html)
    data = gzip.compress(html.encode("utf-8"), compresslevel=9, mtime=0)
    os.makedirs(os.path.dirname(OUT), exist_ok=True)
    old = open(OUT, "rb").read() if os.path.exists(OUT) else None
    if old != data:
        with open(OUT, "wb") as f:
            f.write(data)
    print("UI web : %d octets -> %d octets gzip" % (len(html), len(data)))


bundle()
