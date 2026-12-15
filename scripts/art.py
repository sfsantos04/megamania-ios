#!/usr/bin/env python3
"""Arte ilustrada (gradiente, luz, detalhe) para cada inimigo do Megamania.

Cada inimigo e desenhado dentro da mesma caixa 8 x h do bitmap do ROM
(Hamburgers 8x9, Cookies 8x12 com dois biscoitos em y=4..6 e 9..11, etc.),
de modo que os frames de animacao e os chunks de 4 linhas das ondas impares
continuam alinhados ao ROM. O bitmap do ROM define a silhueta/poses; a arte
e a pele moderna (o mesmo papel que um remaster faria).
"""
import math
from PIL import Image, ImageDraw, ImageFilter

PX = 16
PAD = 1
SS = 2

BRIGHT_TOP = (255, 255, 255)


def lerp(a, b, t):
    return tuple(int(round(a[i] + (b[i] - a[i]) * t)) for i in range(3))


def shade(c, f):
    return tuple(max(0, min(255, int(round(v * f)))) for v in c)


class Cv:
    """Canvas em unidades TIA (1 unidade = 1 pixel do Atari), com supersampling."""

    def __init__(self, w, h):
        self.w, self.h = w, h
        self.k = PX * SS
        self.W = (w + 2 * PAD) * self.k
        self.H = (h + 2 * PAD) * self.k
        self.o = PAD * self.k
        self.img = Image.new('RGBA', (self.W, self.H), (0, 0, 0, 0))
        self.d = ImageDraw.Draw(self.img)

    def box(self, x0, y0, x1, y1):
        k, o = self.k, self.o
        return [o + x0 * k, o + y0 * k, o + x1 * k, o + y1 * k]

    def _mask(self):
        return Image.new('L', (self.W, self.H), 0)

    # --- primitivas preenchidas por gradiente vertical
    def _grad(self, mask, top, bot):
        g = Image.new('RGB', (self.W, self.H), (0, 0, 0))
        gd = ImageDraw.Draw(g)
        ys = [y for y in range(self.H) if mask.crop((0, y, self.W, y + 1)).getbbox()]
        if not ys:
            return
        y0, y1 = ys[0], ys[-1]
        for y in range(y0, y1 + 1):
            t = (y - y0) / max(1, y1 - y0)
            gd.line([(0, y), (self.W, y)], fill=lerp(top, bot, t))
        self.img.paste(g, (0, 0), mask)
        self.d = ImageDraw.Draw(self.img)

    def ell(self, cx, cy, rx, ry, top, bot, outline=None, ow=0.16):
        m = self._mask()
        ImageDraw.Draw(m).ellipse(self.box(cx - rx, cy - ry, cx + rx, cy + ry), fill=255)
        self._grad(m, top, bot)
        if outline:
            self.d.ellipse(self.box(cx - rx, cy - ry, cx + rx, cy + ry),
                           outline=outline, width=max(2, int(ow * self.k)))

    def rrect(self, x0, y0, x1, y1, r, top, bot, outline=None, ow=0.16):
        m = self._mask()
        ImageDraw.Draw(m).rounded_rectangle(self.box(x0, y0, x1, y1), radius=max(1, r * self.k), fill=255)
        self._grad(m, top, bot)
        if outline:
            self.d.rounded_rectangle(self.box(x0, y0, x1, y1), radius=max(1, r * self.k),
                                     outline=outline, width=max(2, int(ow * self.k)))

    def poly(self, pts, top, bot, outline=None, ow=0.16):
        m = self._mask()
        ImageDraw.Draw(m).polygon([(self.o + x * self.k, self.o + y * self.k) for x, y in pts], fill=255)
        self._grad(m, top, bot)
        if outline:
            self.d.polygon([(self.o + x * self.k, self.o + y * self.k) for x, y in pts],
                           outline=outline, width=max(2, int(ow * self.k)))

    def hl(self, cx, cy, rx, ry, alpha=110):
        """brilho especular suave"""
        m = self._mask()
        ImageDraw.Draw(m).ellipse(self.box(cx - rx, cy - ry, cx + rx, cy + ry), fill=alpha)
        m = m.filter(ImageFilter.GaussianBlur(max(1, 0.16 * self.k)))
        self.img.paste(Image.new('RGB', (self.W, self.H), (255, 255, 255)), (0, 0), m)
        self.d = ImageDraw.Draw(self.img)

    def dot(self, cx, cy, r, col):
        self.d.ellipse(self.box(cx - r, cy - r, cx + r, cy + r), fill=col)

    def line(self, pts, col, w=0.22):
        k, o = self.k, self.o
        self.d.line([(o + x * k, o + y * k) for x, y in pts], fill=col,
                    width=max(1, int(w * k)), joint='curve')

    def finish(self, glow=None):
        """Reduz o supersampling e adiciona halo suave."""
        small = self.img.resize((self.W // SS, self.H // SS), Image.LANCZOS)
        if glow:
            base = Image.new('RGBA', small.size, (0, 0, 0, 0))
            alpha = small.split()[3].filter(ImageFilter.GaussianBlur(0.55 * PX))
            base.paste(Image.new('RGB', small.size, glow), (0, 0), alpha.point(lambda v: v // 2))
            base.alpha_composite(small)
            return base
        return small


# ---------------------------------------------------------------- inimigos

def draw_hamburger(h=9, frame=0):
    c = Cv(8, h)
    c.rrect(0.4, 5.0, 7.6, 8.4, 1.6, (232, 168, 86), (150, 92, 36), outline=(88, 50, 18))   # bun de baixo
    c.hl(2.6, 6.4, 2.0, 0.7, 70)
    c.rrect(0.1, 4.3, 7.9, 5.9, 0.8, (96, 54, 32), (46, 24, 12), outline=(34, 18, 8))       # carne
    for i in range(7):                                                                     # textura
        c.dot(0.8 + i * 1.05, 5.05 + (i % 2) * 0.35, 0.16, (128, 78, 46))
    c.poly([(0.2, 4.0), (7.8, 4.0), (7.8, 4.55)], (255, 214, 74), (232, 160, 24))           # queijo
    c.poly([(5.2, 4.45), (6.4, 4.45), (5.8, 5.35)], (255, 224, 110), (240, 170, 30))
    for i in range(9):                                                                     # alface
        cx = 0.35 + i * 0.92
        cy = 3.95 + (0.22 if i % 2 else -0.12)
        c.ell(cx, cy, 0.62, 0.5, (150, 226, 96), (52, 150, 48), outline=(26, 92, 30), ow=0.1)
    c.ell(4.0, 2.55, 3.75, 2.15, (250, 190, 96), (188, 116, 44), outline=(104, 60, 22))    # pao de cima
    c.hl(2.7, 1.5, 1.9, 0.75, 120)
    for sx, sy in [(2.2, 1.55), (3.5, 1.05), (4.9, 1.5), (3.0, 2.35), (5.6, 2.25), (1.4, 2.45)]:
        off = 0.18 if frame == 1 else 0.0
        c.ell(sx + off, sy, 0.34, 0.19, (255, 240, 200), (236, 206, 150), outline=(196, 150, 86), ow=0.06)
    return c.finish(glow=(255, 150, 40))


def draw_cookie_pair(h=12, frame=0):
    c = Cv(8, h)
    for base in (4, 9):
        cy = base + 1.5
        c.ell(4.0, cy, 3.85, 1.55, (236, 186, 110), (150, 96, 40), outline=(96, 56, 20))   # biscoito
        c.hl(2.9, cy - 0.55, 1.6, 0.4, 110)
        for sx, sy, r in [(2.0, cy - 0.35, 0.34), (3.6, cy + 0.25, 0.38), (5.2, cy - 0.3, 0.33),
                          (6.3, cy + 0.35, 0.28), (4.4, cy - 0.6, 0.24)]:
            dx = 0.25 if frame == 1 else 0.0
            c.dot(sx + dx, sy, r, (74, 40, 18))
    return c.finish(glow=(255, 190, 70))


def draw_bug(h=9, frame=0):
    c = Cv(8, h)
    for base in (0.8, 4.0, 7.0):
        cy = base + 0.95
        c.ell(4.0, cy, 3.5, 0.95, (92, 210, 150), (22, 96, 82), outline=(10, 54, 48))       # corpo
        c.hl(3.1, cy - 0.35, 1.2, 0.24, 110)
        for lx in (1.4, 2.6, 5.4, 6.6):                                                     # patas
            c.line([(lx, cy + 0.55), (lx + (-0.3 if lx < 4 else 0.3), cy + 1.05)], (16, 62, 54), 0.2)
        c.dot(5.85, cy - 0.18, 0.2, (250, 244, 180))                                        # olho
        c.dot(5.85, cy - 0.18, 0.09, (30, 20, 10))
        off = 0.22 if frame == 2 else 0.0
        c.line([(5.9 + off, cy - 0.6), (6.7 + off, cy - 1.02)], (200, 240, 120), 0.14)       # antena
    return c.finish(glow=(90, 230, 90))


def draw_tire(h=13, frame=0):
    c = Cv(8, h)
    cy = 8.0 if h >= 13 else 6.5
    c.ell(4.0, cy, 3.85, 4.35, (58, 60, 74), (14, 14, 22), outline=(6, 6, 12))               # pneu
    for i in range(14):                                                                     # sulcos
        a = i * (2 * math.pi / 14) + 0.2
        x0, y0 = 4.0 + math.cos(a) * 3.1, cy + math.sin(a) * 3.5
        x1, y1 = 4.0 + math.cos(a) * 3.8, cy + math.sin(a) * 4.25
        c.line([(x0, y0), (x1, y1)], (92, 96, 112), 0.2)
    c.ell(4.0, cy, 2.35, 2.75, (214, 220, 234), (104, 114, 134), outline=(58, 64, 80))      # aro
    c.hl(3.1, cy - 1.4, 1.0, 0.5, 120)
    for i in range(5):                                                                      # raios
        a = i * (2 * math.pi / 5) + 0.3
        c.line([(4.0, cy), (4.0 + math.cos(a) * 2.0, cy + math.sin(a) * 2.35)], (84, 94, 114), 0.26)
    c.ell(4.0, cy, 0.62, 0.72, (250, 214, 120), (176, 110, 30), outline=(96, 58, 12))       # cubo
    c.ell(4.0, cy, 0.24, 0.28, (40, 30, 20), (20, 14, 10))
    if frame:
        c.hl(2.2, cy - 2.2, 0.8, 0.4, 90)
    return c.finish(glow=(190, 90, 255))


def draw_diamond(h=9, frame=0):
    c = Cv(8, h)
    cy = 4.6
    c.poly([(0.3, cy - 2.6), (2.3, cy - 3.3), (5.7, cy - 3.3), (7.7, cy - 2.6),
            (7.7, cy - 0.9), (4.0, cy + 3.6), (0.3, cy - 0.9)],
           (206, 232, 255), (86, 108, 236), outline=(24, 34, 96))                          # gema
    c.poly([(2.3, cy - 3.3), (5.7, cy - 3.3), (4.0, cy - 0.9), (2.6, cy - 0.9)],
           (250, 252, 255), (188, 218, 255))                                               # mesa
    c.poly([(0.3, cy - 0.9), (2.6, cy - 0.9), (4.0, cy + 3.6)], (176, 206, 255), (60, 78, 190))
    c.poly([(7.7, cy - 0.9), (5.4, cy - 0.9), (4.0, cy + 3.6)], (120, 146, 240), (40, 54, 150))
    c.line([(0.3, cy - 0.9), (7.7, cy - 0.9)], (236, 246, 255), 0.2)
    c.line([(2.6, cy - 0.9), (2.3, cy - 3.3)], (255, 255, 255), 0.14)
    c.line([(5.4, cy - 0.9), (5.7, cy - 3.3)], (220, 236, 255), 0.14)
    if frame % 2:
        c.hl(3.0, cy - 2.3, 0.7, 0.35, 150)
    return c.finish(glow=(120, 150, 255))


def draw_iron(h=12, frame=0):
    c = Cv(8, h)
    top = (196, 226, 255) if frame != 1 else (150, 200, 255)
    c.poly([(0.5, 10.6), (1.1, 7.1), (3.0, 5.1), (5.4, 4.9), (7.4, 6.4), (7.6, 10.6)],
           top, (52, 96, 190), outline=(18, 40, 96))                                        # corpo
    c.poly([(0.8, 10.3), (7.3, 10.3), (7.3, 11.4), (0.8, 11.4)], (240, 248, 255), (120, 150, 210),
           outline=(30, 50, 100))                                                           # base
    c.rrect(1.4, 3.6, 6.4, 4.9, 0.6, (60, 66, 92), (26, 28, 44), outline=(14, 16, 26))      # cabo
    c.hl(3.4, 6.3, 1.6, 0.9, 110)
    for i in range(3):                                                                      # vapor
        cy = 3.1 - i * 1.0 - (frame * 0.35)
        c.ell(6.2 + i * 0.3, cy, 0.5, 0.42, (240, 248, 255), (190, 214, 250), outline=(150, 180, 230), ow=0.07)
    return c.finish(glow=(110, 170, 255))


def draw_bowtie(h=9, frame=0):
    c = Cv(8, h)
    cy = 4.5
    c.poly([(0.2, cy - 3.2), (3.5, cy - 1.0), (3.5, cy + 1.0), (0.2, cy + 3.2)],
           (226, 232, 246), (98, 106, 168), outline=(28, 32, 66))                           # aba esquerda
    c.poly([(7.8, cy - 3.2), (4.5, cy - 1.0), (4.5, cy + 1.0), (7.8, cy + 3.2)],
           (226, 232, 246), (98, 106, 168), outline=(28, 32, 66))
    c.poly([(0.5, cy - 2.6), (2.9, cy - 0.9), (2.9, cy + 0.2), (0.5, cy + 1.2)], (250, 252, 255), (188, 198, 232))
    c.poly([(7.5, cy - 2.6), (5.1, cy - 0.9), (5.1, cy + 0.2), (7.5, cy + 1.2)], (250, 252, 255), (188, 198, 232))
    c.rrect(3.2, cy - 1.5, 4.8, cy + 1.5, 0.6, (190, 150, 255), (88, 56, 190), outline=(40, 24, 96))  # no
    c.hl(3.9, cy - 0.7, 0.5, 0.3, 120)
    if frame in (1, 2):
        c.hl(1.6, cy - 1.8, 1.0, 0.4, 80)
    return c.finish(glow=(150, 170, 255))


def draw_dice(h=11, frame=0):
    c = Cv(8, h)
    c.rrect(0.6, 1.0, 7.4, 9.4, 1.5, (252, 248, 228), (206, 196, 160), outline=(112, 102, 78))  # dado
    c.poly([(0.6, 1.0), (7.4, 1.0), (6.9, 2.2), (1.1, 2.2)], (255, 255, 250), (226, 222, 200))
    c.poly([(7.4, 1.0), (7.2, 8.2), (7.4, 9.4)], (176, 166, 132), (140, 130, 100))
    c.hl(2.6, 2.6, 1.6, 0.6, 120)
    pips = [(2.3, 3.5), (5.7, 3.5), (2.3, 6.9), (5.7, 6.9)]
    if frame == 1:
        pips += [(4.0, 5.2)]
    elif frame == 2:
        pips = [(2.3, 3.3), (5.7, 3.3), (4.0, 5.2), (2.3, 7.1), (5.7, 7.1)]
    for px, py in pips:
        c.dot(px, py, 0.72, (54, 46, 34))
        c.dot(px - 0.15, py - 0.15, 0.26, (120, 108, 86))
    return c.finish(glow=(255, 200, 70))


def draw_ship(h=22, frame=0):
    c = Cv(8, h)
    top = 10.0                                                                 # nave ocupa y 10..22
    # asas
    c.poly([(0.1, top + 7.2), (2.0, top + 5.2), (2.9, top + 7.4), (1.6, top + 11.4)],
           (206, 228, 248), (74, 104, 150), outline=(24, 36, 64))
    c.poly([(7.9, top + 7.2), (6.0, top + 5.2), (5.1, top + 7.4), (6.4, top + 11.4)],
           (206, 228, 248), (74, 104, 150), outline=(24, 36, 64))
    # fuselagem
    c.poly([(4.0, top + 0.6), (5.7, top + 6.0), (5.1, top + 11.6), (2.9, top + 11.6), (2.3, top + 6.0)],
           (232, 242, 255), (64, 96, 146), outline=(18, 28, 54))
    c.poly([(4.0, top + 1.3), (4.9, top + 5.4), (4.0, top + 7.2), (3.1, top + 5.4)],
           (120, 236, 255), (24, 96, 190))                                     # canopy
    c.hl(3.7, top + 3.2, 0.5, 1.0, 150)
    # motores
    c.rrect(2.1, top + 11.0, 3.4, top + 11.8, 0.3, (200, 220, 245), (60, 86, 130))
    c.rrect(4.6, top + 11.0, 5.9, top + 11.8, 0.3, (200, 220, 245), (60, 86, 130))
    c.ell(2.75, top + 12.6, 0.62, 0.9 + (0.2 if frame else 0), (190, 246, 255), (40, 130, 255))
    c.ell(5.25, top + 12.6, 0.62, 0.9 + (0.2 if frame else 0), (190, 246, 255), (40, 130, 255))
    # canhoes
    c.rrect(0.9, top + 4.6, 1.7, top + 7.4, 0.3, (220, 236, 255), (70, 100, 150), outline=(24, 36, 64), ow=0.1)
    c.rrect(6.3, top + 4.6, 7.1, top + 7.4, 0.3, (220, 236, 255), (70, 100, 150), outline=(24, 36, 64), ow=0.1)
    return c.finish(glow=(70, 170, 255))


DRAW = {0: draw_hamburger, 1: draw_cookie_pair, 2: draw_bug, 3: draw_tire,
        4: draw_diamond, 5: draw_iron, 6: draw_bowtie, 7: draw_dice}


def draw_enemy(sid, frame, h):
    return DRAW[sid](h=h, frame=frame)


def draw_blaster(h=22):
    return draw_ship(h)
