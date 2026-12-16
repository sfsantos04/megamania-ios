#!/usr/bin/env python3
"""Processa a arte AI (ref/ai/ai_<id>.png) e monta os sprites do jogo.

- tira o fundo magenta (HSV + maior componente conexo + feather)
- encaixa no box 8 x h TIA (largura 256 px), respeitando a faixa de linhas que o
  ROM usa por inimigo (cookies/ferros/pneus comecam na linha 4)
- grava docs/sprites/e_*.png, chunks de 4 linhas e imagesets

Ids sem arte AI mantem o render 3D atual (nao sobrescreve).
"""
import json, os, sys
from collections import deque
from PIL import Image, ImageChops, ImageFilter

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SPR = os.path.join(ROOT, 'docs', 'sprites')
ASSET = os.path.join(ROOT, 'Assets', 'Assets.xcassets')
AI = os.path.join(ROOT, 'ref', 'ai')
FRAME_H = {0: [9, 9, 9], 1: [12, 12, 16], 2: [9, 9, 9], 3: [13, 13, 18], 4: [9, 9, 9, 21],
           5: [12, 12, 16], 6: [9, 9, 9, 9], 7: [11, 11, 11]}
ROW_START = {1: 4, 3: 4, 5: 4}      # chunks visiveis comecam na linha 4
SPRITE_W = 256


def largest_component(mask, thresh=128):
    """mantem so o maior blob de mask (L). Trabalha em 160 px para ser rapido."""
    w, h = mask.size
    sc = 160.0 / max(w, h)
    sm = mask.resize((max(8, int(w * sc)), max(8, int(h * sc))), Image.BILINEAR)
    sw, sh = sm.size
    px = sm.load()
    seen = [[False] * sw for _ in range(sh)]
    best = []
    for y0 in range(sh):
        for x0 in range(sw):
            if seen[y0][x0] or px[x0, y0] <= thresh:
                continue
            q = deque([(x0, y0)])
            seen[y0][x0] = True
            comp = []
            while q:
                x, y = q.popleft()
                comp.append((x, y))
                for dx, dy in ((1, 0), (-1, 0), (0, 1), (0, -1)):
                    nx, ny = x + dx, y + dy
                    if 0 <= nx < sw and 0 <= ny < sh and not seen[ny][nx] and px[nx, ny] > thresh:
                        seen[ny][nx] = True
                        q.append((nx, ny))
            if len(comp) > len(best):
                best = comp
    keep = Image.new('L', (sw, sh), 0)
    kp = keep.load()
    for x, y in best:
        kp[x, y] = 255
    keep = keep.filter(ImageFilter.MaxFilter(3)).resize((w, h), Image.BILINEAR)
    return ImageChops.multiply(mask, keep)


def key_magenta(img):
    rgb = img.convert('RGB')
    hsv = rgb.convert('HSV')
    h, s, v = hsv.split()
    mh = h.point(lambda x: 255 if 176 <= x <= 244 else 0)     # matiz magenta/rosa
    ms = s.point(lambda x: 255 if x > 95 else 0)
    bg = ImageChops.multiply(mh, ms)
    # sombra escura no chao tambem e fundo
    dark = v.point(lambda x: 255 if x < 46 else 0)
    bg = ImageChops.lighter(bg, ImageChops.multiply(dark, ms))
    fg = ImageChops.invert(bg)
    fg = largest_component(fg, 128)
    a = fg.filter(ImageFilter.GaussianBlur(1.1))
    a = a.point(lambda x: 255 if x > 200 else (0 if x < 70 else int((x - 70) * 255 / 130)))
    out = rgb.convert('RGBA')
    out.putalpha(a)
    return out


def fit_box(art, fw, fh, band_top_frac):
    """Encaixa art (RGBA já sem fundo) no box fw x fh, na faixa vertical [band..1]."""
    bbox = art.split()[3].getbbox()
    if bbox:
        art = art.crop(bbox)
    top = int(round(fh * band_top_frac))
    band_h = fh - top
    margin = 0.04
    maxw, maxh = fw * (1 - 2 * margin), band_h * (1 - 2 * margin)
    s = min(maxw / art.width, maxh / art.height)
    nw, nh = max(1, int(art.width * s)), max(1, int(art.height * s))
    art = art.resize((nw, nh), Image.LANCZOS)
    canvas = Image.new('RGBA', (fw, fh), (0, 0, 0, 0))
    canvas.alpha_composite(art, ((fw - nw) // 2, top + (band_h - nh) // 2))
    return canvas



def chunk_fit(img):
    """chunk = inimigo inteiro, sem distorcer: recorta o conteudo e encaixa (contain) no bloco 8x4."""
    bb = img.split()[3].getbbox()
    if bb:
        img = img.crop(bb)
    W, H = 256, 128
    s = min(W / img.width, H / img.height)
    nw, nh = max(1, int(img.width * s)), max(1, int(img.height * s))
    out = Image.new('RGBA', (W, H), (0, 0, 0, 0))
    out.alpha_composite(img.resize((nw, nh), Image.LANCZOS), ((W - nw) // 2, (H - nh) // 2))
    return out

def save_imageset(name, img):
    d = os.path.join(ASSET, f'{name}.imageset')
    os.makedirs(d, exist_ok=True)
    img.save(os.path.join(d, f'{name}.png'))
    json.dump({'images': [{'idiom': 'universal', 'filename': f'{name}.png', 'scale': '3x'}],
               'info': {'author': 'xcode', 'version': 1}},
              open(os.path.join(d, 'Contents.json'), 'w'), indent=2)


def source_for(sid):
    for name in (f'ai_{sid}.png', f'ai_{sid}_1.png', f'test_flux.png'):
        p = os.path.join(AI, name)
        if os.path.exists(p) and (sid == 0 or not name.startswith('test')):
            return p
    return None


def process(sid):
    src = source_for(sid)
    if not src:
        return None
    art = key_magenta(Image.open(src))
    for k, h in enumerate(FRAME_H[sid]):
        fw = SPRITE_W
        fh = int(round(SPRITE_W * h / 8.0))
        band = ROW_START.get(sid, 0) / float(h)
        img = fit_box(art, fw, fh, band)
        img.save(os.path.join(SPR, f'e_{sid}_{k}.png'))
        save_imageset(f'Sprite_{sid}_{k}', img)
        for ch in range(4):
            dirs = 'ESWD'[ch] if ch < 4 else 'E'
            c = chunk_fit(img)
            c.save(os.path.join(SPR, f'c_{sid}_{k}_{ch}.png'))
            save_imageset(f'Chunk_{sid}_{k}_{ch}', c)
    print('ok', sid, src, art.size)
    return True


if __name__ == '__main__':
    ids = [int(a) for a in sys.argv[1:]] or list(range(8))
    done = [i for i in ids if process(i)]
    print('processados:', done)
