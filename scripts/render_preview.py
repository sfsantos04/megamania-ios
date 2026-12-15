#!/usr/bin/env python3
"""Render de preview 1080x1920 a partir de um frame JSON do nucleo C (mm_cli).

NAO e screenshot do simulador iOS: desenha o mesmo frame com a mesma arte
(sprites neon gerados do ROM) e o mesmo layout do GameScene.swift.
uso: render_preview.py frame.json saida.png
"""
import json, os, sys, random
from PIL import Image, ImageDraw, ImageFilter, ImageFont

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SPR = os.path.join(ROOT, 'docs', 'sprites')
W, H = 1080, 1920
S = W / 160.0                # escala do campo TIA -> tela
FIELD_Y = 280                # topo do campo 160x192 na tela
PX = 16                      # pixels por pixel TIA nos PNGs
PAD = 1

PALETTE = {0: (255, 190, 60), 1: (60, 200, 255), 2: (150, 240, 40), 3: (255, 90, 220),
           4: (170, 120, 255), 5: (110, 170, 255), 6: (255, 110, 110), 7: (255, 210, 90)}
NAMES = ['HAMBURGERS', 'COOKIES', 'BUGS', 'RADIAL TIRES', 'DIAMONDS', 'STEAM IRONS',
         'BOW TIES', 'SPACE DICE']
ODD_CHUNKS = {1: [1, 2, None], 3: [1, 2, 3], 5: [1, 2, None], 7: [0, 1, 2]}
FRAME_H = {0: [9, 9, 9], 1: [12, 12, 16], 2: [9, 9, 9], 3: [13, 13, 18], 4: [9, 9, 9, 21],
           5: [12, 12, 16], 6: [9, 9, 9, 9], 7: [11, 11, 11]}

FB = '/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf'
FM = '/usr/share/fonts/truetype/dejavu/DejaVuSansMono-Bold.ttf'


def font(path, size):
    return ImageFont.truetype(path, size)


def tracked(draw, x, y, text, fnt, fill, tracking=0.0, anchor='l'):
    """Texto com espacamento entre letras. anchor: l/c/r."""
    widths = [draw.textlength(ch, font=fnt) for ch in text]
    total = sum(widths) + tracking * (len(text) - 1)
    if anchor == 'c':
        x -= total / 2
    elif anchor == 'r':
        x -= total
    for ch, w in zip(text, widths):
        draw.text((x, y), ch, font=fnt, fill=fill)
        x += w + tracking
    return total


def background():
    img = Image.new('RGB', (W, H), (5, 2, 14))
    d = ImageDraw.Draw(img)
    top, bot = (8, 4, 22), (19, 9, 46)
    for y in range(H):
        t = y / H
        d.line([(0, y), (W, y)], fill=tuple(int(top[i] + (bot[i] - top[i]) * t) for i in range(3)))
    # brilho central
    glow = Image.new('L', (W, H), 0)
    gd = ImageDraw.Draw(glow)
    for r in range(700, 0, -8):
        v = int(46 * (1 - r / 700))
        gd.ellipse([W / 2 - r, FIELD_Y + 420 - r * 0.7, W / 2 + r, FIELD_Y + 420 + r * 0.7], fill=v)
    glow = glow.filter(ImageFilter.GaussianBlur(60))
    img.paste(Image.new('RGB', (W, H), (44, 24, 96)), (0, 0), glow)
    d = ImageDraw.Draw(img)
    rnd = random.Random(7)
    for _ in range(220):
        x = rnd.randint(0, W - 1)
        y = rnd.randint(0, H - 1)
        v = rnd.randint(90, 220)
        d.point((x, y), fill=(v, v, min(255, v + 40)))
    return img


def sprite(name, tw=None, th=None):
    im = Image.open(os.path.join(SPR, name)).convert('RGBA')
    return im.resize((int(tw), int(th)), Image.LANCZOS)


def crop_chunk(name, frame_h, chunk):
    im = Image.open(os.path.join(SPR, name)).convert('RGBA')
    y0 = (PAD + chunk * 4) * PX
    y1 = y0 + 4 * PX
    return im.crop((0, y0, im.width, min(im.height, y1)))


def draw_frame(img, fr):
    d = ImageDraw.Draw(img)
    wave = fr['wave']
    attack = fr['attackWave']
    odd = (wave % 2) == 1
    # --- topo: wordmark / score / onda
    f_title = font(FM, 40)
    t = Image.new('RGBA', (W, 90), (0, 0, 0, 0))
    td = ImageDraw.Draw(t)
    tracked(td, W / 2, 8, 'M E G A M A N I A', f_title, (125, 249, 255, 255))
    img.paste(Image.new('RGB', (W, 90), (30, 140, 200)), (0, 0), t.split()[3].point(lambda v: v // 3))
    img.paste(t, (0, 0), t)
    d = ImageDraw.Draw(img)
    f_small = font(FB, 22)
    f_score = font(FB, 86)
    f_wave = font(FB, 40)
    f_name = font(FB, 24)
    tracked(d, 70, 112, 'SCORE', f_small, (120, 104, 190), 6)
    score = f"{fr['score']:06d}"
    d.text((66, 136), score, font=f_score, fill=(240, 246, 255))
    tracked(d, W - 70, 112, f"WAVE {wave + 1:02d}", f_wave, (240, 246, 255), 3, anchor='r')
    col = PALETTE[attack]
    tracked(d, W - 70, 162, NAMES[attack], f_name, col, 4, anchor='r')

    # --- campo
    ax, ay = 0, FIELD_Y
    anim = fr['animFrame']

    def blit(im, tx, ty, tw, th):
        im2 = im.resize((int(tw), int(th)), Image.LANCZOS)
        img.alpha_composite(im2, (int(ax + (tx - PAD) * S), int(ay + (ty - PAD) * S)))

    for e in fr['enemies']:
        sid = e['id']
        k = anim % len(FRAME_H[sid])
        name = f'e_{sid}_{k}.png'
        if odd:
            chunk = ODD_CHUNKS.get(sid, [0, 1, 2])[e['row']]
            if chunk is None:
                continue
            img_ = crop_chunk(name, FRAME_H[sid][k], chunk)
            blit(img_, e['x'], e['y'], 10 * S, (img_.height / PX) * S)
        else:
            blit(sprite(name, 10 * PX, (FRAME_H[sid][k] + 2) * PX),
                 e['x'], e['y'], 10 * S, (FRAME_H[sid][k] + 2) * S)

    # nave
    blit(sprite('ship.png', 10 * PX, 24 * PX), fr['playerX'], 144, 10 * S, 24 * S)

    # misseis
    if fr.get('missile'):
        mx, my = fr['missile']
        glow = Image.new('RGBA', (int(8 * S), int(14 * S)), (0, 0, 0, 0))
        gd = ImageDraw.Draw(glow)
        gd.rounded_rectangle([glow.width * 0.3, 0, glow.width * 0.7, glow.height - 1],
                             radius=6, fill=(120, 235, 255, 70))
        img.alpha_composite(glow.filter(ImageFilter.GaussianBlur(9)),
                            (int(ax + (mx + 1) * S - glow.width / 2), int(ay + (my - 2) * S)))
        d = ImageDraw.Draw(img)
        d.rounded_rectangle([ax + (mx + 1) * S - S * 0.6, ay + my * S,
                             ax + (mx + 1) * S + S * 0.6, ay + (my + 6) * S],
                            radius=S * 0.6, fill=(225, 252, 255))
    for mx, my in fr.get('em') or []:
        d = ImageDraw.Draw(img)
        d.rounded_rectangle([ax + (mx + 1) * S - S * 0.6, ay + my * S,
                             ax + (mx + 1) * S + S * 0.6, ay + (my + 6) * S],
                            radius=S * 0.6, fill=(255, 77, 77))

    # --- barra de energia
    d = ImageDraw.Draw(img)
    by = 1640
    tracked(d, 70, by + 2, 'ENERGY', font(FB, 26), (150, 136, 220), 4)
    bx0, bx1 = 290, W - 70
    d.rounded_rectangle([bx0, by, bx1, by + 34], radius=17, fill=(26, 16, 48))
    frac = max(0.0, min(1.0, fr['energy'] / 83.0))
    fillw = int((bx1 - bx0 - 8) * frac)
    if fillw > 8:
        bar = Image.new('RGB', (fillw, 26), (255, 214, 70))
        bd = ImageDraw.Draw(bar)
        for x in range(fillw):
            t = x / max(1, fillw - 1)
            bd.line([(x, 0), (x, 25)], fill=(255, int(214 - 70 * t), int(70 - 30 * t)))
        mask = Image.new('L', (fillw, 26), 0)
        ImageDraw.Draw(mask).rounded_rectangle([0, 0, fillw - 1, 25], radius=13, fill=255)
        img.paste(bar, (bx0 + 4, by + 4), mask)
    if frac > 0.05:
        d = ImageDraw.Draw(img)
        cx = bx0 + 4 + fillw - 22
        d.rounded_rectangle([cx, by + 4, cx + 26, by + 30], radius=8, fill=(255, 60, 60))

    # vidas
    for i in range(fr['lives']):
        sh = Image.open(os.path.join(SPR, 'ship.png')).convert('RGBA').resize((int(7 * S), int(17 * S)), Image.LANCZOS)
        img.alpha_composite(sh, (int(70 + i * 7.5 * S), int(by + 60)))

    # rodape
    d = ImageDraw.Draw(img)
    tracked(d, W - 70, by + 62, 'ARRASTE PARA MOVER', font(FB, 22), (110, 96, 170), 4, anchor='r')
    return img


def main():
    fr = json.load(open(sys.argv[1]))
    out = sys.argv[2]
    img = background().convert('RGBA')
    img = draw_frame(img, fr)
    img.convert('RGB').save(out, quality=95)
    print('ok', out, img.size)


if __name__ == '__main__':
    main()
