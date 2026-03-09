#!/usr/bin/env python3
"""
chess_gui.py  —  Pygame GUI for the C++ chess engine (UCI protocol)

Requirements:
    pip install pygame

Run:
    python3 chess_gui.py              # auto-detects engine next to this script
    python3 chess_gui.py /path/to/chess
"""

import sys
import os
import subprocess
import threading
import queue
import time
import pygame

# ─────────────────────────────────────────────────────────────────────────────
#  Config
# ─────────────────────────────────────────────────────────────────────────────
SQ       = 80          # square size in pixels
BOARD_PX = SQ * 8
W        = BOARD_PX + 240   # extra panel on right
H        = BOARD_PX + 60    # status bar at bottom
FPS      = 60

# Colours
C_LIGHT   = (240, 217, 181)
C_DARK    = (181, 136,  99)
C_SEL     = (100, 200, 100, 160)
C_HINT    = (100, 180, 255, 140)
C_LAST    = (255, 220,  50, 120)
C_CHECK   = (230,  50,  50, 180)
C_PANEL   = ( 30,  30,  30)
C_WHITE   = (255, 255, 255)
C_LGRAY   = (180, 180, 180)
C_DGRAY   = (100, 100, 100)
C_GREEN   = ( 80, 200, 80)
C_RED     = (220,  80, 80)
C_GOLD    = (255, 200,  50)
C_BG      = ( 20,  20,  20)

# ─────────────────────────────────────────────────────────────────────────────
#  Piece rendering
# ─────────────────────────────────────────────────────────────────────────────
_SCRIPT_DIR  = os.path.dirname(os.path.abspath(__file__))

_PIECE_NAME  = {
     1: 'wP',  2: 'wN',  3: 'wB',  4: 'wQ',  5: 'wK',  6: 'wR',
    -1: 'bP', -2: 'bN', -3: 'bB', -4: 'bQ', -5: 'bK', -6: 'bR',
}

_PNG_RAW     = {}   # piece_value -> original pygame.Surface (loaded once)
_PIECE_CACHE = {}   # (piece_value, sz) -> scaled Surface


def _load_piece_pngs():
    cwd = os.getcwd()
    script = _SCRIPT_DIR
    dirs_to_try = []
    for base in [script, cwd]:
        dirs_to_try.append(base)
        dirs_to_try.append(os.path.join(base, "pieces"))

    seen = set()
    dirs_to_try = [d for d in dirs_to_try if not (d in seen or seen.add(d))]

    print(f"[pieces] Searching for PNGs in:")
    for d in dirs_to_try:
        print(f"           {d}")

    for val, name in _PIECE_NAME.items():
        for d in dirs_to_try:
            for ext in ("png", "PNG"):
                path = os.path.join(d, f"{name}.{ext}")
                if os.path.exists(path):
                    try:
                        _PNG_RAW[val] = pygame.image.load(path)
                        print(f"[pieces] loaded {name}.{ext}  ({path})")
                        break
                    except Exception as e:
                        print(f"[pieces] ERROR loading {path}: {e}")
            if val in _PNG_RAW:
                break

    if _PNG_RAW:
        print(f"[pieces] {len(_PNG_RAW)}/12 piece images loaded.")
    else:
        print("[pieces] No PNG files found — using built-in vector pieces.")


# ─────────────────────────────────────────────────────────────────────────────
#  NEW: strip the white / near-white box background from piece PNGs
# ─────────────────────────────────────────────────────────────────────────────
def _remove_white_bg(surface, threshold=210):
    """
    Make every pixel whose R, G and B channels are all above `threshold`
    fully transparent.  Works on the outer boxy background that surrounds
    the piece art in these particular PNG files.
    """
    surface = surface.convert_alpha()
    try:
        import pygame.surfarray as sa
        arr   = sa.pixels3d(surface)   # shape (w, h, 3) — locks surface
        alpha = sa.pixels_alpha(surface)
        # Build a boolean mask: True where the pixel is near-white
        mask = (arr[:, :, 0] > threshold) & \
               (arr[:, :, 1] > threshold) & \
               (arr[:, :, 2] > threshold)
        alpha[mask] = 0           # punch those pixels out
        del arr, alpha            # release surface locks immediately
    except Exception:
        # pygame.surfarray might not be available (rare); fall back gracefully
        surface.set_colorkey((255, 255, 255), pygame.RLEACCEL)
    return surface


def _make_piece_surface(piece, sz):
    """
    Render one chess piece at sz×sz — vector fallback when no PNG is found.
    """
    is_white = piece > 0
    ap = abs(piece)
    S  = sz * 4   # 4× supersampling

    surf = pygame.Surface((S, S), pygame.SRCALPHA)

    if is_white:
        FILL = (255, 255, 255)
        DARK = (200, 200, 200)
        OUT  = ( 40,  40,  40)
    else:
        FILL = ( 72,  72,  72)
        DARK = ( 45,  45,  45)
        OUT  = ( 20,  20,  20)

    OW = max(3, S // 14)

    def s(v):  return int(v * S)
    def cx():  return S // 2

    def rrect(x, y, w, h, r=None, color=FILL, outline=True):
        if r is None: r = max(2, min(w, h) // 4)
        if outline:
            pygame.draw.rect(surf, OUT, (x-OW//2, y-OW//2, w+OW, h+OW),
                             border_radius=r + OW//2)
        pygame.draw.rect(surf, color, (x, y, w, h), border_radius=r)

    def circ(x, y, r, color=FILL, outline=True):
        if outline:
            pygame.draw.circle(surf, OUT, (int(x), int(y)), int(r + OW//2))
        pygame.draw.circle(surf, color, (int(x), int(y)), int(r))

    def poly(pts, color=FILL, outline=True):
        ipts = [(int(p[0]), int(p[1])) for p in pts]
        if outline:
            pygame.draw.polygon(surf, OUT, ipts)
        pygame.draw.polygon(surf, color, ipts)
        if outline:
            pygame.draw.polygon(surf, OUT, ipts, OW)

    def draw_base(y0=0.74, y1=0.90, xl=0.10, xr=0.90):
        rrect(s(xl), s(y0), s(xr-xl), s(y1-y0), r=max(2, s(0.04)))

    def draw_collar(y0, xl=0.28, xr=0.72):
        rrect(s(xl), s(y0), s(xr-xl), s(0.06), r=max(2, s(0.02)))

    if ap == 1:
        circ(cx(), s(0.27), s(0.19))
        poly([
            (s(0.40), s(0.43)),
            (s(0.60), s(0.43)),
            (s(0.64), s(0.62)),
            (s(0.58), s(0.68)),
            (s(0.42), s(0.68)),
            (s(0.36), s(0.62)),
        ])
        draw_collar(0.68, 0.32, 0.68)
        draw_base(0.74, 0.90, 0.18, 0.82)

    elif ap == 2:
        head = [
            (s(0.38), s(0.10)), (s(0.50), s(0.16)), (s(0.66), s(0.12)),
            (s(0.74), s(0.22)), (s(0.72), s(0.38)), (s(0.78), s(0.50)),
            (s(0.74), s(0.62)), (s(0.58), s(0.66)), (s(0.28), s(0.66)),
            (s(0.22), s(0.54)), (s(0.24), s(0.40)), (s(0.18), s(0.32)),
            (s(0.24), s(0.22)), (s(0.32), s(0.18)), (s(0.30), s(0.10)),
        ]
        poly(head)
        poly([(s(0.38),s(0.10)),(s(0.44),s(0.17)),(s(0.34),s(0.19))],
             color=DARK, outline=False)
        circ(s(0.52), s(0.30), s(0.05), color=OUT, outline=False)
        circ(s(0.22), s(0.38), s(0.03), color=DARK, outline=False)
        pygame.draw.lines(surf, DARK, False, [
            (s(0.50),s(0.16)),(s(0.64),s(0.14)),
            (s(0.72),s(0.28)),(s(0.70),s(0.42)),
        ], max(2, OW//3))
        poly([(s(0.26),s(0.66)),(s(0.76),s(0.66)),
              (s(0.78),s(0.74)),(s(0.24),s(0.74))])
        draw_base(0.74, 0.90, 0.14, 0.86)

    elif ap == 3:
        head_cx = cx(); head_cy = s(0.26); head_r = s(0.18)
        circ(head_cx, head_cy, head_r)
        slit_w = max(3, OW); slit_h = s(0.16)
        pygame.draw.rect(surf, OUT,
                         (head_cx-slit_w//2-OW//2, head_cy-head_r-OW//2,
                          slit_w+OW, slit_h+OW//2))
        pygame.draw.rect(surf, FILL,
                         (head_cx-slit_w//2, head_cy-head_r, slit_w, slit_h))
        poly([(s(0.40),s(0.40)),(s(0.60),s(0.40)),(s(0.68),s(0.58)),
              (s(0.70),s(0.68)),(s(0.30),s(0.68)),(s(0.32),s(0.58))])
        draw_collar(0.68, 0.26, 0.74)
        draw_base(0.74, 0.90, 0.14, 0.86)

    elif ap == 6:
        br = max(2, s(0.04))
        rrect(s(0.16), s(0.10), s(0.26), s(0.26), r=br)
        rrect(s(0.58), s(0.10), s(0.26), s(0.26), r=br)
        rrect(s(0.16), s(0.30), s(0.68), s(0.08), r=1)
        rrect(s(0.20), s(0.36), s(0.60), s(0.34), r=br)
        pygame.draw.rect(surf, OUT,
                         (s(0.37)-OW//2, s(0.42)-OW//2, s(0.26)+OW, s(0.20)+OW),
                         border_radius=max(1,br//2))
        pygame.draw.rect(surf, DARK,
                         (s(0.37), s(0.42), s(0.26), s(0.20)),
                         border_radius=max(1,br//2))
        draw_collar(0.70, 0.22, 0.78)
        draw_base(0.76, 0.90, 0.12, 0.88)

    elif ap == 4:
        orb_y = s(0.22); orb_r = s(0.11)
        orb_xs = [s(0.22), s(0.50), s(0.78)]
        crown = [
            (s(0.10),s(0.56)),(s(0.10),s(0.32)),(s(0.22),s(0.42)),
            (s(0.34),s(0.24)),(s(0.50),s(0.38)),(s(0.66),s(0.24)),
            (s(0.78),s(0.42)),(s(0.90),s(0.32)),(s(0.90),s(0.56)),
        ]
        poly(crown)
        for ox in orb_xs: circ(ox, orb_y, orb_r)
        poly([(s(0.10),s(0.56)),(s(0.90),s(0.56)),
              (s(0.84),s(0.70)),(s(0.16),s(0.70))])
        draw_collar(0.70, 0.18, 0.82)
        draw_base(0.76, 0.90, 0.12, 0.88)

    elif ap == 5:
        cross_cx = cx()
        rrect(cross_cx-s(0.06), s(0.05), s(0.12), s(0.28), r=max(1,s(0.02)))
        rrect(cross_cx-s(0.14), s(0.12), s(0.28), s(0.10), r=max(1,s(0.02)))
        circ(cx(), s(0.44), s(0.16))
        body = [
            (s(0.16),s(0.56)),(s(0.26),s(0.46)),(s(0.34),s(0.54)),
            (s(0.42),s(0.50)),(s(0.50),s(0.52)),(s(0.58),s(0.50)),
            (s(0.66),s(0.54)),(s(0.74),s(0.46)),(s(0.84),s(0.56)),
            (s(0.82),s(0.70)),(s(0.18),s(0.70)),
        ]
        poly(body)
        draw_collar(0.70, 0.20, 0.80)
        draw_base(0.76, 0.90, 0.12, 0.88)

    return pygame.transform.smoothscale(surf, (sz, sz))


# ─────────────────────────────────────────────────────────────────────────────
#  MODIFIED: get_piece_surface — removes white bg, scales pieces larger
# ─────────────────────────────────────────────────────────────────────────────
def get_piece_surface(piece, sz):
    """
    Return a sz×sz transparent Surface for this piece.
    PNG path: strips white background, scales piece to 92 % of the square.
    Vector path: unchanged (already transparent).
    """
    key = (piece, sz)
    if key not in _PIECE_CACHE:
        if piece in _PNG_RAW:
            # convert_alpha() must be called after display.set_mode()
            raw = _remove_white_bg(_PNG_RAW[piece].convert_alpha())
            rw, rh = raw.get_size()
            # Fill 92 % of the square — noticeably bigger than the old fit-exactly
            target = int(sz * 0.92)
            scale  = min(target / rw, target / rh)
            nw     = max(1, int(rw * scale))
            nh     = max(1, int(rh * scale))
            scaled  = pygame.transform.smoothscale(raw, (nw, nh))
            surface = pygame.Surface((sz, sz), pygame.SRCALPHA)
            surface.blit(scaled, ((sz - nw) // 2, (sz - nh) // 2))
            _PIECE_CACHE[key] = surface
        else:
            _PIECE_CACHE[key] = _make_piece_surface(piece, sz)
    return _PIECE_CACHE[key]


def draw_piece(surf, piece, rect):
    ps = get_piece_surface(piece, rect.width)
    surf.blit(ps, rect.topleft)

# ─────────────────────────────────────────────────────────────────────────────
#  Python board
# ─────────────────────────────────────────────────────────────────────────────
INIT_GRID = [
    [-6,-2,-3,-4,-5,-3,-2,-6],
    [-1,-1,-1,-1,-1,-1,-1,-1],
    [ 0, 0, 0, 0, 0, 0, 0, 0],
    [ 0, 0, 0, 0, 0, 0, 0, 0],
    [ 0, 0, 0, 0, 0, 0, 0, 0],
    [ 0, 0, 0, 0, 0, 0, 0, 0],
    [ 1, 1, 1, 1, 1, 1, 1, 1],
    [ 6, 2, 3, 4, 5, 3, 2, 6],
]

def _grid_copy(g):
    return [row[:] for row in g]

def _is_attacked(grid, r, c, by_white):
    def inb(r_, c_): return 0 <= r_ < 8 and 0 <= c_ < 8
    pdir = 1 if by_white else -1
    pawn = 1 if by_white else -1
    for dc in (-1, 1):
        nr, nc = r + pdir, c + dc
        if inb(nr, nc) and grid[nr][nc] == pawn:
            return True
    knight = 2 if by_white else -2
    for dr, dc in [(-2,-1),(-2,1),(-1,-2),(-1,2),(2,-1),(2,1),(1,-2),(1,2)]:
        nr, nc = r+dr, c+dc
        if inb(nr, nc) and grid[nr][nc] == knight:
            return True
    bq = (3, 4) if by_white else (-3, -4)
    for dr, dc in [(-1,-1),(-1,1),(1,-1),(1,1)]:
        nr, nc = r+dr, c+dc
        while inb(nr, nc):
            p = grid[nr][nc]
            if p != 0:
                if p in bq: return True
                break
            nr += dr; nc += dc
    rq = (6, 4) if by_white else (-6, -4)
    for dr, dc in [(-1,0),(1,0),(0,-1),(0,1)]:
        nr, nc = r+dr, c+dc
        while inb(nr, nc):
            p = grid[nr][nc]
            if p != 0:
                if p in rq: return True
                break
            nr += dr; nc += dc
    king = 5 if by_white else -5
    for dr in (-1,0,1):
        for dc in (-1,0,1):
            if dr == 0 and dc == 0: continue
            nr, nc = r+dr, c+dc
            if inb(nr, nc) and grid[nr][nc] == king:
                return True
    return False


def _king_in_check(grid, white):
    target = 5 if white else -5
    for r in range(8):
        for c in range(8):
            if grid[r][c] == target:
                return _is_attacked(grid, r, c, not white)
    return False


class PyBoard:
    def __init__(self):
        self.reset()

    def reset(self):
        self.grid       = [row[:] for row in INIT_GRID]
        self.white_turn = True
        self.ep_row     = -1
        self.ep_col     = -1
        self.wck = self.wcq = self.bck = self.bcq = True
        self.last_from  = None
        self.last_to    = None

    def apply(self, uci_move):
        fc = ord(uci_move[0]) - ord('a')
        fr = 8 - int(uci_move[1])
        tc = ord(uci_move[2]) - ord('a')
        tr = 8 - int(uci_move[3])
        promo_char = uci_move[4] if len(uci_move) >= 5 else None

        piece = self.grid[fr][fc]
        ap    = abs(piece)
        isW   = piece > 0

        self.last_from = (fr, fc)
        self.last_to   = (tr, tc)

        if ap == 1 and fc != tc and self.grid[tr][tc] == 0:
            self.grid[fr][tc] = 0

        if ap == 5:
            if tc - fc == 2:
                self.grid[fr][5] = self.grid[fr][7]; self.grid[fr][7] = 0
            elif fc - tc == 2:
                self.grid[fr][3] = self.grid[fr][0]; self.grid[fr][0] = 0

        promo_piece = piece
        if promo_char:
            pmap = {'q': 4, 'r': 6, 'b': 3, 'n': 2}
            v = pmap.get(promo_char, 4)
            promo_piece = v if isW else -v

        self.grid[tr][tc] = promo_piece
        self.grid[fr][fc] = 0

        if piece ==  5: self.wck = self.wcq = False
        if piece == -5: self.bck = self.bcq = False
        if fr==7 and fc==0: self.wcq = False
        if fr==7 and fc==7: self.wck = False
        if fr==0 and fc==0: self.bcq = False
        if fr==0 and fc==7: self.bck = False
        if tr==7 and tc==7: self.wck = False
        if tr==7 and tc==0: self.wcq = False
        if tr==0 and tc==7: self.bck = False
        if tr==0 and tc==0: self.bcq = False

        self.ep_row = self.ep_col = -1
        if ap == 1 and abs(tr - fr) == 2:
            self.ep_row = (fr + tr) // 2
            self.ep_col = fc

        self.white_turn = not self.white_turn

    def piece_at(self, r, c):
        return self.grid[r][c]

    def find_king(self, white):
        target = 5 if white else -5
        for r in range(8):
            for c in range(8):
                if self.grid[r][c] == target:
                    return (r, c)
        return None

    def legal_dests(self, fr, fc):
        piece = self.grid[fr][fc]
        if piece == 0: return []
        isW = piece > 0
        if isW != self.white_turn: return []
        pseudo = self._pseudo_dests(fr, fc)
        legal  = []
        for (tr, tc) in pseudo:
            if self._is_legal_move(fr, fc, tr, tc):
                legal.append((tr, tc))
        return legal

    def _apply_to_grid(self, g, fr, fc, tr, tc):
        g = _grid_copy(g)
        piece = g[fr][fc]
        ap    = abs(piece)
        if ap == 1 and fc != tc and g[tr][tc] == 0:
            g[fr][tc] = 0
        if ap == 5:
            if tc - fc == 2:
                g[fr][5] = g[fr][7]; g[fr][7] = 0
            elif fc - tc == 2:
                g[fr][3] = g[fr][0]; g[fr][0] = 0
        g[tr][tc] = piece
        g[fr][fc] = 0
        return g

    def _is_legal_move(self, fr, fc, tr, tc):
        g2 = self._apply_to_grid(self.grid, fr, fc, tr, tc)
        isW = self.grid[fr][fc] > 0
        return not _king_in_check(g2, isW)

    def _pseudo_dests(self, fr, fc):
        piece = self.grid[fr][fc]
        if piece == 0: return []
        isW = piece > 0
        ap  = abs(piece)
        res = []

        def inb(r, c): return 0 <= r < 8 and 0 <= c < 8
        def can(r, c):
            if not inb(r, c): return False
            t = self.grid[r][c]
            return t == 0 or (t > 0) != isW

        if ap == 1:
            d     = -1 if isW else 1
            start = 6  if isW else 1
            nr = fr + d
            if inb(nr, fc) and self.grid[nr][fc] == 0:
                res.append((nr, fc))
                if fr == start and self.grid[fr+2*d][fc] == 0:
                    res.append((fr+2*d, fc))
            for dc in (-1, 1):
                nr, nc = fr+d, fc+dc
                if inb(nr, nc):
                    t = self.grid[nr][nc]
                    if (t != 0 and (t>0) != isW) or \
                       (nr == self.ep_row and nc == self.ep_col):
                        res.append((nr, nc))

        elif ap == 2:
            for dr, dc in [(-2,-1),(-2,1),(-1,-2),(-1,2),
                            (2,-1),(2,1),(1,-2),(1,2)]:
                if can(fr+dr, fc+dc): res.append((fr+dr, fc+dc))

        elif ap in (3, 4, 6):
            dirs = []
            if ap in (3, 4): dirs += [(-1,-1),(-1,1),(1,-1),(1,1)]
            if ap in (6, 4): dirs += [(-1,0),(1,0),(0,-1),(0,1)]
            for dr, dc in dirs:
                r, c = fr+dr, fc+dc
                while inb(r, c):
                    t = self.grid[r][c]
                    if t == 0:
                        res.append((r, c))
                    else:
                        if (t>0) != isW: res.append((r, c))
                        break
                    r += dr; c += dc

        elif ap == 5:
            for dr in (-1,0,1):
                for dc in (-1,0,1):
                    if dr==0 and dc==0: continue
                    if can(fr+dr, fc+dc): res.append((fr+dr, fc+dc))
            if isW and fr==7 and fc==4 and \
               not _king_in_check(self.grid, True):
                if self.wck and self.grid[7][5]==0 and self.grid[7][6]==0 \
                   and not _is_attacked(self.grid, 7, 5, False) \
                   and not _is_attacked(self.grid, 7, 6, False):
                    res.append((7, 6))
                if self.wcq and self.grid[7][3]==0 and self.grid[7][2]==0 \
                   and self.grid[7][1]==0 \
                   and not _is_attacked(self.grid, 7, 3, False) \
                   and not _is_attacked(self.grid, 7, 2, False):
                    res.append((7, 2))
            if not isW and fr==0 and fc==4 and \
               not _king_in_check(self.grid, False):
                if self.bck and self.grid[0][5]==0 and self.grid[0][6]==0 \
                   and not _is_attacked(self.grid, 0, 5, True) \
                   and not _is_attacked(self.grid, 0, 6, True):
                    res.append((0, 6))
                if self.bcq and self.grid[0][3]==0 and self.grid[0][2]==0 \
                   and self.grid[0][1]==0 \
                   and not _is_attacked(self.grid, 0, 3, True) \
                   and not _is_attacked(self.grid, 0, 2, True):
                    res.append((0, 2))
        return res

# ─────────────────────────────────────────────────────────────────────────────
#  UCI Engine wrapper
# ─────────────────────────────────────────────────────────────────────────────
class UCIEngine:
    def __init__(self, path):
        self.proc = subprocess.Popen(
            [path, '--uci'],
            stdin=subprocess.PIPE, stdout=subprocess.PIPE,
            text=True, bufsize=1
        )
        self._q     = queue.Queue()
        self._alive = True
        self._reader = threading.Thread(target=self._read_loop, daemon=True)
        self._reader.start()
        self._send('uci')
        self._wait_for('uciok', timeout=3)
        self._send('isready')
        self._wait_for('readyok', timeout=3)

    def _send(self, cmd):
        self.proc.stdin.write(cmd + '\n')
        self.proc.stdin.flush()

    def _read_loop(self):
        for line in self.proc.stdout:
            self._q.put(line.strip())
        self._alive = False

    def _wait_for(self, token, timeout=10):
        deadline = time.time() + timeout
        while time.time() < deadline:
            try:
                line = self._q.get(timeout=0.1)
                if token in line:
                    return line
            except queue.Empty:
                pass
        return ''

    def new_game(self):
        self._send('ucinewgame')

    def set_skill(self, level):
        self._send(f'setoption name Skill Level value {level}')

    def get_best_move(self, moves_uci, move_time_ms=2000):
        if moves_uci:
            pos = 'position startpos moves ' + ' '.join(moves_uci)
        else:
            pos = 'position startpos'
        self._send(pos)
        self._send(f'go movetime {move_time_ms}')
        while True:
            line = self._wait_for('bestmove', timeout=30)
            if 'bestmove' in line:
                parts = line.split()
                idx = parts.index('bestmove')
                bm = parts[idx+1] if idx+1 < len(parts) else None
                return bm if bm and bm != '0000' else None
            if not self._alive:
                return None

    def quit(self):
        try:
            self._send('quit')
            self.proc.wait(timeout=2)
        except Exception:
            self.proc.kill()

# ─────────────────────────────────────────────────────────────────────────────
#  Rendering helpers
# ─────────────────────────────────────────────────────────────────────────────
def sq_rect(r, c, flipped):
    if flipped:
        dr = 7 - r
        dc = 7 - c
    else:
        dr = r
        dc = c
    return pygame.Rect(dc * SQ, dr * SQ, SQ, SQ)

def px_to_sq(x, y, flipped):
    if x < 0 or x >= BOARD_PX or y < 0 or y >= BOARD_PX:
        return None
    c = x // SQ
    r = y // SQ
    if flipped:
        return (7 - r, 7 - c)
    return (r, c)

def draw_board(surf, board, selected, hints, flipped, coord_font):
    for r in range(8):
        for c in range(8):
            rect = sq_rect(r, c, flipped)
            color = C_LIGHT if (r + c) % 2 == 0 else C_DARK
            pygame.draw.rect(surf, color, rect)

    if board.last_from and board.last_to:
        for sq in (board.last_from, board.last_to):
            overlay = pygame.Surface((SQ, SQ), pygame.SRCALPHA)
            overlay.fill(C_LAST)
            surf.blit(overlay, sq_rect(*sq, flipped).topleft)

    king_sq = board.find_king(board.white_turn)
    if king_sq and _king_in_check(board.grid, board.white_turn):
        overlay = pygame.Surface((SQ, SQ), pygame.SRCALPHA)
        overlay.fill(C_CHECK)
        surf.blit(overlay, sq_rect(*king_sq, flipped).topleft)

    if selected:
        overlay = pygame.Surface((SQ, SQ), pygame.SRCALPHA)
        overlay.fill(C_SEL)
        surf.blit(overlay, sq_rect(*selected, flipped).topleft)

    for (hr, hc) in hints:
        overlay = pygame.Surface((SQ, SQ), pygame.SRCALPHA)
        overlay.fill(C_HINT)
        surf.blit(overlay, sq_rect(hr, hc, flipped).topleft)
        cx = sq_rect(hr, hc, flipped).centerx
        cy = sq_rect(hr, hc, flipped).centery
        t = board.grid[hr][hc]
        if t != 0:
            pygame.draw.circle(surf, (100, 160, 240), (cx, cy), SQ//2 - 4, 4)

    for r in range(8):
        for c in range(8):
            p = board.grid[r][c]
            if p == 0: continue
            rect = sq_rect(r, c, flipped)
            draw_piece(surf, p, rect)

    for i in range(8):
        rank = str(8 - i) if not flipped else str(i + 1)
        col  = C_DARK if i % 2 == 0 else C_LIGHT
        lbl  = coord_font.render(rank, True, col)
        surf.blit(lbl, (2, i * SQ + 2))
        file_ = chr(ord('a') + i) if not flipped else chr(ord('h') - i)
        col   = C_LIGHT if i % 2 == 0 else C_DARK
        lbl   = coord_font.render(file_, True, col)
        surf.blit(lbl, (i * SQ + SQ - lbl.get_width() - 2, BOARD_PX - lbl.get_height() - 2))

def draw_panel(surf, board, moves, status_msg, skill, human_white, thinking,
               game_over, resign_rect_out,
               small_font, med_font, big_font):
    panel = pygame.Rect(BOARD_PX, 0, 240, H)
    pygame.draw.rect(surf, C_PANEL, panel)

    x = BOARD_PX + 12
    y = 12

    title = big_font.render("Chess Engine", True, C_GOLD)
    surf.blit(title, (x, y)); y += title.get_height() + 8

    if game_over:
        col = C_GOLD
        lbl = med_font.render(status_msg or "Game Over", True, col)
    else:
        side = "White to move" if board.white_turn else "Black to move"
        col  = C_WHITE if board.white_turn else C_LGRAY
        lbl  = med_font.render(side, True, col)
    surf.blit(lbl, (x, y)); y += lbl.get_height() + 6

    if status_msg and not game_over:
        is_bad = any(w in status_msg for w in ("Check", "Checkmate", "Resign"))
        sl = small_font.render(status_msg, True, C_RED if is_bad else C_GREEN)
        surf.blit(sl, (x, y))
    y += 28

    if thinking and not game_over:
        dots = '.' * (int(time.time() * 2) % 4)
        tl = small_font.render(f"AI thinking{dots}", True, C_GOLD)
        surf.blit(tl, (x, y))
    y += 24

    skill_names = {1: 'Easy', 2: 'Medium', 3: 'Hard'}
    sl2 = small_font.render(f"Difficulty: {skill_names.get(skill,'?')}", True, C_LGRAY)
    surf.blit(sl2, (x, y)); y += sl2.get_height() + 4

    hc = small_font.render(f"You: {'White' if human_white else 'Black'}", True, C_LGRAY)
    surf.blit(hc, (x, y)); y += hc.get_height() + 12

    resign_rect = None
    if not game_over:
        resign_rect = pygame.Rect(x, y, 100, 28)
        pygame.draw.rect(surf, (160, 40, 40), resign_rect, border_radius=5)
        rl = small_font.render("Resign  (R)", True, C_WHITE)
        surf.blit(rl, (resign_rect.centerx - rl.get_width()//2,
                       resign_rect.centery - rl.get_height()//2))
        y += 36
    if resign_rect_out is not None:
        resign_rect_out.clear()
        if resign_rect:
            resign_rect_out.append(resign_rect)

    pygame.draw.line(surf, C_DGRAY, (x, y), (x + 210, y)); y += 10

    ml = small_font.render("Moves:", True, C_LGRAY)
    surf.blit(ml, (x, y)); y += ml.get_height() + 4
    recent = moves[-16:]
    for i in range(0, len(recent), 2):
        num = (len(moves) - len(recent) + i) // 2 + 1
        line = f"{num}. {recent[i]}"
        if i+1 < len(recent): line += f"  {recent[i+1]}"
        mv_lbl = small_font.render(line, True, C_WHITE)
        surf.blit(mv_lbl, (x, y)); y += mv_lbl.get_height() + 2

    y = H - 110
    pygame.draw.line(surf, C_DGRAY, (x, y), (x + 210, y)); y += 8
    for hint in ["U  — undo", "F  — flip board", "N  — new game", "ESC — menu"]:
        hl = small_font.render(hint, True, C_DGRAY)
        surf.blit(hl, (x, y)); y += hl.get_height() + 3

# ─────────────────────────────────────────────────────────────────────────────
#  Menu screen
# ─────────────────────────────────────────────────────────────────────────────
def run_menu(screen, clock, big_font, med_font, small_font):
    human_white = True
    skill       = 2
    buttons = {}

    def make_btn(label, rect, active, key):
        color = C_GOLD if active else C_DGRAY
        pygame.draw.rect(screen, color, rect, border_radius=6)
        txt = med_font.render(label, True, C_BG if active else C_LGRAY)
        screen.blit(txt, (rect.centerx - txt.get_width()//2,
                          rect.centery - txt.get_height()//2))
        buttons[key] = (rect, label)

    while True:
        screen.fill(C_BG)
        cx = W // 2

        title = big_font.render("Chess Engine v3", True, C_GOLD)
        screen.blit(title, (cx - title.get_width()//2, 60))

        sub = med_font.render("Choose your settings", True, C_LGRAY)
        screen.blit(sub, (cx - sub.get_width()//2, 120))

        lbl = med_font.render("Play as:", True, C_WHITE)
        screen.blit(lbl, (cx - lbl.get_width()//2, 180))
        make_btn("White", pygame.Rect(cx-130, 215, 110, 44), human_white,  'white')
        make_btn("Black", pygame.Rect(cx+ 20, 215, 110, 44), not human_white, 'black')

        lbl2 = med_font.render("Difficulty:", True, C_WHITE)
        screen.blit(lbl2, (cx - lbl2.get_width()//2, 290))
        make_btn("Easy",   pygame.Rect(cx-195, 325, 110, 44), skill==1, 'easy')
        make_btn("Medium", pygame.Rect(cx- 55, 325, 110, 44), skill==2, 'medium')
        make_btn("Hard",   pygame.Rect(cx+ 85, 325, 110, 44), skill==3, 'hard')

        start_rect = pygame.Rect(cx-90, 420, 180, 52)
        pygame.draw.rect(screen, C_GREEN, start_rect, border_radius=8)
        st = big_font.render("Play!", True, C_BG)
        screen.blit(st, (start_rect.centerx - st.get_width()//2,
                         start_rect.centery - st.get_height()//2))

        hint = small_font.render("ESC to quit", True, C_DGRAY)
        screen.blit(hint, (cx - hint.get_width()//2, H - 40))

        pygame.display.flip()
        clock.tick(FPS)

        for event in pygame.event.get():
            if event.type == pygame.QUIT:
                return None
            if event.type == pygame.KEYDOWN and event.key == pygame.K_ESCAPE:
                return None
            if event.type == pygame.MOUSEBUTTONDOWN and event.button == 1:
                mx, my = event.pos
                if buttons.get('white') and buttons['white'][0].collidepoint(mx, my):
                    human_white = True
                elif buttons.get('black') and buttons['black'][0].collidepoint(mx, my):
                    human_white = False
                elif buttons.get('easy') and buttons['easy'][0].collidepoint(mx, my):
                    skill = 1
                elif buttons.get('medium') and buttons['medium'][0].collidepoint(mx, my):
                    skill = 2
                elif buttons.get('hard') and buttons['hard'][0].collidepoint(mx, my):
                    skill = 3
                elif start_rect.collidepoint(mx, my):
                    return (human_white, skill)

# ─────────────────────────────────────────────────────────────────────────────
#  Promotion dialog
# ─────────────────────────────────────────────────────────────────────────────
def run_promotion_dialog(screen, clock, is_white, med_font):
    choices = [
        (4, 'q', 'Queen'),
        (6, 'r', 'Rook'),
        (3, 'b', 'Bishop'),
        (2, 'n', 'Knight'),
    ]
    rects = []
    bw, bh = 120, 100
    total_w = bw * len(choices) + 10 * (len(choices)-1)
    sx = W//2 - total_w//2
    sy = H//2 - bh//2

    while True:
        overlay = pygame.Surface((W, H), pygame.SRCALPHA)
        overlay.fill((0, 0, 0, 170))
        screen.blit(overlay, (0, 0))

        lbl = med_font.render("Promote to:", True, C_WHITE)
        screen.blit(lbl, (W//2 - lbl.get_width()//2, sy - 40))

        rects.clear()
        for i, (pv, pc, name) in enumerate(choices):
            r = pygame.Rect(sx + i*(bw+10), sy, bw, bh)
            rects.append((r, pc))
            pygame.draw.rect(screen, C_DARK, r, border_radius=8)
            pygame.draw.rect(screen, C_GOLD, r, 2, border_radius=8)
            piece_rect = pygame.Rect(r.x + 10, r.y + 6, bw - 20, bh - 28)
            draw_piece(screen, pv if is_white else -pv, piece_rect)
            ns = med_font.render(name, True, C_LGRAY)
            screen.blit(ns, (r.centerx - ns.get_width()//2, r.bottom - ns.get_height() - 4))

        pygame.display.flip()
        clock.tick(FPS)

        for event in pygame.event.get():
            if event.type == pygame.QUIT: return 'q'
            if event.type == pygame.MOUSEBUTTONDOWN and event.button == 1:
                mx, my = event.pos
                for rect, pc in rects:
                    if rect.collidepoint(mx, my):
                        return pc
            if event.type == pygame.KEYDOWN:
                key_map = {pygame.K_q:'q', pygame.K_r:'r', pygame.K_b:'b', pygame.K_n:'n'}
                if event.key in key_map:
                    return key_map[event.key]

# ─────────────────────────────────────────────────────────────────────────────
#  Main game loop
# ─────────────────────────────────────────────────────────────────────────────
def is_pawn_promotion(board, fr, fc, tr, tc):
    p = board.grid[fr][fc]
    if abs(p) != 1: return False
    if p > 0 and tr == 0: return True
    if p < 0 and tr == 7: return True
    return False

def is_king_attacked(board):
    return _king_in_check(board.grid, board.white_turn)


def run_game(screen, clock, engine, human_white, skill, fonts):
    coord_font, small_font, med_font, big_font = fonts

    skill_time = {1: 500, 2: 2000, 3: 5000}
    engine.set_skill(skill)
    engine.new_game()

    board        = PyBoard()
    moves        = []
    selected     = None
    hints        = []
    flipped      = not human_white
    thinking     = False
    ai_thread    = None
    ai_result    = [None]
    status       = ""
    game_over    = False
    resign_rects = []

    def request_ai_move():
        nonlocal thinking
        thinking     = True
        ai_result[0] = None
        def worker():
            mv = engine.get_best_move(moves, move_time_ms=skill_time[skill])
            ai_result[0] = mv if mv else '0000'
        t = threading.Thread(target=worker, daemon=True)
        t.start()
        return t

    def do_game_over_check():
        nonlocal game_over, status, thinking
        in_check  = is_king_attacked(board)
        winner    = "Black" if board.white_turn else "White"
        status    = f"Checkmate! {winner} wins!" if in_check else "Stalemate — Draw!"
        game_over = True
        thinking  = False

    if not human_white:
        ai_thread = request_ai_move()

    while True:
        if thinking and ai_result[0] is not None:
            mv = ai_result[0]
            if mv and mv != '0000':
                board.apply(mv)
                moves.append(mv)
                thinking  = False
                ai_thread = None
                status    = ""
                if not game_over:
                    probe = engine.get_best_move(moves, move_time_ms=50)
                    if probe is None or probe == '0000':
                        do_game_over_check()
            else:
                do_game_over_check()

        human_turn = (board.white_turn == human_white) and not thinking and not game_over

        screen.fill(C_BG)
        board_surf = pygame.Surface((BOARD_PX, BOARD_PX))
        draw_board(board_surf, board, selected, hints, flipped, coord_font)
        screen.blit(board_surf, (0, 0))
        draw_panel(screen, board, moves, status, skill, human_white,
                   thinking, game_over, resign_rects,
                   small_font, med_font, big_font)

        pygame.display.flip()
        clock.tick(FPS)

        for event in pygame.event.get():
            if event.type == pygame.QUIT:
                return 'quit'

            if event.type == pygame.KEYDOWN:
                if event.key == pygame.K_ESCAPE:
                    return 'menu'
                if event.key == pygame.K_n:
                    return 'menu'
                if event.key == pygame.K_f:
                    flipped  = not flipped
                    selected = None; hints = []
                if event.key == pygame.K_r and not game_over:
                    winner  = "Black" if human_white else "White"
                    status  = f"You resigned. {winner} wins!"
                    game_over = True
                    thinking  = False
                if event.key == pygame.K_u and not thinking and not game_over:
                    if len(moves) >= 2:
                        moves.pop(); moves.pop()
                    elif len(moves) == 1:
                        moves.pop()
                    board.reset()
                    for m in moves: board.apply(m)
                    selected = None; hints = []
                    status   = "Move undone"

            if event.type == pygame.MOUSEBUTTONDOWN and event.button == 1:
                mx, my = event.pos

                if not game_over:
                    for rr in resign_rects:
                        if rr.collidepoint(mx, my):
                            winner  = "Black" if human_white else "White"
                            status  = f"You resigned. {winner} wins!"
                            game_over = True
                            thinking  = False

                if not human_turn:
                    continue

                sq = px_to_sq(mx, my, flipped)
                if sq is None:
                    selected = None; hints = []; continue

                r, c = sq
                p    = board.piece_at(r, c)

                if selected is None:
                    if p != 0 and (p > 0) == human_white:
                        selected = (r, c)
                        hints    = board.legal_dests(r, c)
                else:
                    fr, fc = selected
                    if (r, c) == selected:
                        selected = None; hints = []; continue
                    if p != 0 and (p > 0) == human_white:
                        selected = (r, c)
                        hints    = board.legal_dests(r, c)
                        continue

                    if (r, c) not in hints:
                        selected = None; hints = []
                        continue

                    uci        = f"{chr(ord('a')+fc)}{8-fr}{chr(ord('a')+c)}{8-r}"
                    promo_char = ''
                    if is_pawn_promotion(board, fr, fc, r, c):
                        promo_char = run_promotion_dialog(
                            screen, clock, human_white, med_font)

                    full_move = uci + promo_char
                    board.apply(full_move)
                    moves.append(full_move)
                    selected = None; hints = []
                    status   = ""
                    ai_thread = request_ai_move()

    return 'menu'

# ─────────────────────────────────────────────────────────────────────────────
#  Entry point
# ─────────────────────────────────────────────────────────────────────────────
def find_engine():
    script_dir = os.path.dirname(os.path.abspath(__file__))
    candidates = [
        os.path.join(script_dir, 'chess'),
        os.path.join(script_dir, 'chess.exe'),
        './chess',
        './chess.exe',
    ]
    if len(sys.argv) > 1:
        candidates.insert(0, sys.argv[1])
    for c in candidates:
        if os.path.isfile(c) and os.access(c, os.X_OK):
            return c
    return None

def main():
    pygame.init()
    _load_piece_pngs()
    screen = pygame.display.set_mode((W, H))
    pygame.display.set_caption("Chess Engine v3")
    clock  = pygame.time.Clock()

    coord_font = pygame.font.SysFont('dejavusans,arial,helvetica', 14)
    small_font = pygame.font.SysFont('dejavusans,arial,helvetica', 15)
    med_font   = pygame.font.SysFont('dejavusans,arial,helvetica', 19, bold=True)
    big_font   = pygame.font.SysFont('dejavusans,arial,helvetica', 24, bold=True)
    if coord_font is None: coord_font = pygame.font.Font(None, 16)
    if small_font is None: small_font = pygame.font.Font(None, 17)
    if med_font   is None: med_font   = pygame.font.Font(None, 21)
    if big_font   is None: big_font   = pygame.font.Font(None, 26)

    engine_path = find_engine()
    if engine_path is None:
        screen.fill(C_BG)
        err   = med_font.render("Engine binary 'chess' not found!", True, C_RED)
        hint  = small_font.render("Compile with:  g++ -std=c++17 -O2 -o chess main.cpp", True, C_LGRAY)
        hint2 = small_font.render("Then run:  python3 chess_gui.py", True, C_LGRAY)
        screen.blit(err,  (W//2 - err.get_width()//2,  H//2 - 50))
        screen.blit(hint, (W//2 - hint.get_width()//2, H//2))
        screen.blit(hint2,(W//2 - hint2.get_width()//2,H//2 + 25))
        pygame.display.flip()
        waiting = True
        while waiting:
            for e in pygame.event.get():
                if e.type in (pygame.QUIT, pygame.KEYDOWN): waiting = False
        pygame.quit()
        return

    fonts = (coord_font, small_font, med_font, big_font)

    try:
        engine = UCIEngine(engine_path)
    except Exception as ex:
        print(f"Failed to start engine: {ex}")
        pygame.quit()
        return

    state = 'menu'
    human_white = True
    skill       = 2

    while state != 'quit':
        if state == 'menu':
            result = run_menu(screen, clock, big_font, med_font, small_font)
            if result is None:
                state = 'quit'
            else:
                human_white, skill = result
                state = 'game'
        elif state == 'game':
            state = run_game(screen, clock, engine, human_white, skill, fonts)

    engine.quit()
    pygame.quit()

if __name__ == '__main__':
    main()