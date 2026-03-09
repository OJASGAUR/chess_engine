#!/usr/bin/env python3
"""
download_pieces.py
──────────────────
Downloads the 12 chess piece PNGs from chess.com and saves them
in the same folder as this script with the names expected by chess_gui.py:
  wP.png  wN.png  wB.png  wR.png  wQ.png  wK.png
  bP.png  bN.png  bB.png  bR.png  bQ.png  bK.png

Run once from your chess_engine folder:
    python3 download_pieces.py
"""

import urllib.request
import os
import sys

BASE_URL = "https://assets-themes.chess.com/image/ejgfv/150/"

# chess.com filename  →  chess_gui.py filename
PIECES = {
    "wp.png": "wP.png",
    "wn.png": "wN.png",
    "wb.png": "wB.png",
    "wr.png": "wR.png",
    "wq.png": "wQ.png",
    "wk.png": "wK.png",
    "bp.png": "bP.png",
    "bn.png": "bN.png",
    "bb.png": "bB.png",
    "br.png": "bR.png",
    "bq.png": "bQ.png",
    "bk.png": "bK.png",
}

# Save next to this script (same folder as chess_gui.py)
OUT_DIR = os.path.dirname(os.path.abspath(__file__))

headers = {
    "User-Agent": (
        "Mozilla/5.0 (Macintosh; Intel Mac OS X 10_15_7) "
        "AppleWebKit/537.36 (KHTML, like Gecko) "
        "Chrome/124.0.0.0 Safari/537.36"
    )
}

ok = 0
for src_name, dst_name in PIECES.items():
    url      = BASE_URL + src_name
    out_path = os.path.join(OUT_DIR, dst_name)

    try:
        req = urllib.request.Request(url, headers=headers)
        with urllib.request.urlopen(req, timeout=10) as resp:
            data = resp.read()
        with open(out_path, "wb") as f:
            f.write(data)
        print(f"  ✓  {dst_name}  ({len(data)//1024} KB)")
        ok += 1
    except Exception as e:
        print(f"  ✗  {dst_name}  — FAILED: {e}", file=sys.stderr)

print(f"\n{ok}/12 pieces downloaded to: {OUT_DIR}")
if ok == 12:
    print("All done! Run:  python3 chess_gui.py")
else:
    print("Some downloads failed — check your internet connection and try again.")