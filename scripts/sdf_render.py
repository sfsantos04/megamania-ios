#!/usr/bin/env python3
"""Renderiza os sprites 3D (tools/sdf_sprites.c) e grava PNGs + imagesets.

uso: sdf_render.py [/caminho/do/binario]
"""
import json, os, subprocess, sys
from PIL import Image, ImageDraw, ImageEnhance, ImageFilter

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
BIN = sys.argv[1] if len(sys.argv) > 1 else '/tmp/sdf_sprites'
SPR = os.path.join(ROOT, 'docs', 'sprites')
ASSET = os.path.join(ROOT, 'Assets', 'Assets.xcassets')
FRAME_H = {0: [9, 9, 9], 1: [12, 12, 16], 2: [9, 9, 9], 3: [13, 13, 18], 4: [9, 9, 9, 21],
           5: [12, 12, 16], 6: [9, 9, 9, 9], 7: [11, 11, 11]}
W = 320


def render(sid, frame, h):
    H = int(round(W * (h + 2) / 10.0))
    raw = '/tmp/_sdf.rgba'
    subprocess.run([BIN, str(sid), str(frame), str(W), str(H), raw, str(h)], check=True)
    im = Image.frombytes('RGBA', (W, H), open(raw, 'rb').read())
    # contraste/cor + bloom mais forte nas areas claras
    rgb = ImageEnhance.Contrast(im.convert('RGB')).enhance(1.18)
    rgb = ImageEnhance.Color(rgb).enhance(1.22)
    rgb = ImageEnhance.Brightness(rgb).enhance(1.06)
    im = Image.merge('RGBA', (*rgb.split(), im.split()[3]))
    a = im.split()[3]
    bright = im.convert('RGB').point(lambda v: int(min(255, v * 0.85)))
    b2 = a.filter(ImageFilter.GaussianBlur(10)).point(lambda v: min(255, int(v * 0.85)))
    glow = Image.merge('RGBA', (*bright.split(), b2))
    out = Image.new('RGBA', im.size, (0, 0, 0, 0))
    out.alpha_composite(glow)
    out.alpha_composite(im)
    return out


def crop_chunk(full, ch, h):
    # chunk = inimigo inteiro encaixado (contain) no bloco 8x4
    return chunk_fit(full)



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


def main():
    os.makedirs(SPR, exist_ok=True)
    n = 0
    for sid in range(8):
        for k, h in enumerate(FRAME_H[sid]):
            img = render(sid, k, h)
            img.save(os.path.join(SPR, f'e_{sid}_{k}.png'))
            save_imageset(f'Sprite_{sid}_{k}', img)
            n += 1
            for ch in range(4):
                c = crop_chunk(img, ch, h)
                c.save(os.path.join(SPR, f'c_{sid}_{k}_{ch}.png'))
                save_imageset(f'Chunk_{sid}_{k}_{ch}', c)
                n += 1
    # nave: 22 linhas, mas o desenho ocupa so as ultimas 12 -> recorta a caixa 8x22 inteira
    full = render(8, 0, 22)
    H24 = full.height
    y0 = int(round(H24 * 11 / 24.0))   # PAD(1) + 10 linhas
    y1 = int(round(H24 * 23 / 24.0))   # PAD(1) + 22 linhas
    ship = full.crop((0, y0, full.width, y1)).resize((256, 384), Image.LANCZOS)
    ship.save(os.path.join(SPR, 'ship.png'))
    save_imageset('Ship', ship)
    n += 1
    print(n, 'imagens')

    # folha de contato
    sheet = Image.new('RGBA', (1500, 980), (10, 6, 24, 255))
    x = y = 16
    rowh = 0
    for sid in range(8):
        for k in range(len(FRAME_H[sid])):
            im = Image.open(os.path.join(SPR, f'e_{sid}_{k}.png'))
            s = 160.0 / im.height
            im = im.resize((int(im.width * s), 160), Image.LANCZOS)
            if x + im.width > 1490:
                x = 16
                y += rowh + 10
                rowh = 0
            sheet.alpha_composite(im, (x, y))
            x += im.width + 8
            rowh = max(rowh, 160)
    sh = Image.open(os.path.join(SPR, 'ship.png'))
    s = 200.0 / sh.height
    sh = sh.resize((int(sh.width * s), 200), Image.LANCZOS)
    if x + sh.width > 1490:
        x = 16
        y += rowh + 10
    sheet.alpha_composite(sh, (x, y))
    sheet.convert('RGB').save(os.path.join(ROOT, 'docs', 'sprites_sheet.png'))
    print('sheet ok')


if __name__ == '__main__':
    main()
