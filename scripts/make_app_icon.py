#!/usr/bin/env python3
"""Gera o AppIcon 1024x1024 (hamburguer neon + nave) e o AccentColor."""
import json, os, sys
from PIL import Image, ImageDraw, ImageFilter

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(ROOT, 'scripts'))
import art

def main():
    cover = os.path.join(ROOT, 'ref', 'icon_cover.jpg')
    aset0 = os.path.join(ROOT, 'Assets', 'Assets.xcassets', 'AppIcon.appiconset')
    os.makedirs(aset0, exist_ok=True)
    if os.path.exists(cover):
        im = Image.open(cover).convert('RGB')
        W, H = im.size
        sc = W / 1512.0
        art = im.crop((int(150 * sc), int(540 * sc), int(1360 * sc), int(1505 * sc)))
        w, h = art.size
        side = min(w, h)
        x0 = (w - side) // 2 + int(0.10 * side)
        sq = art.crop((x0, 0, x0 + side, side))
        box = (112, 250, 957, 1095)
        sq = sq.crop(box).resize((1024, 1024), Image.LANCZOS)
        sq.save(os.path.join(aset0, 'icon-1024.png'))
        os.makedirs(os.path.join(ROOT, 'docs'), exist_ok=True)
        sq.resize((120, 120), Image.LANCZOS).save(os.path.join(ROOT, 'docs', 'icon-120.png'))
        json.dump({'images': [{'idiom': 'universal', 'platform': 'ios', 'size': '1024x1024',
                               'filename': 'icon-1024.png'}],
                   'info': {'author': 'xcode', 'version': 1}},
                  open(os.path.join(aset0, 'Contents.json'), 'w'), indent=2)
        accent = os.path.join(ROOT, 'Assets', 'Assets.xcassets', 'AccentColor.colorset')
        os.makedirs(accent, exist_ok=True)
        json.dump({'colors': [{'idiom': 'universal', 'color': {'color-space': 'srgb',
                                                               'components': {'red': '0.490', 'green': '0.976',
                                                                              'blue': '1.000', 'alpha': '1.000'}}}],
                   'info': {'author': 'xcode', 'version': 1}},
                  open(os.path.join(accent, 'Contents.json'), 'w'), indent=2)
        print('icone da capa:', os.path.join(aset0, 'icon-1024.png'))
        return
    data = json.load(open(os.path.join(ROOT, 'tools', 'sprites.json')))
    SIZE = 1024
    icon = Image.new('RGBA', (SIZE, SIZE), (0, 0, 0, 255))
    d = ImageDraw.Draw(icon)
    for y in range(SIZE):
        t = y / SIZE
        d.line([(0, y), (SIZE, y)], fill=(int(6 + 14 * t), int(3 + 6 * t), int(22 + 34 * t), 255))
    # halo central
    halo = Image.new('L', (SIZE, SIZE), 0)
    hd = ImageDraw.Draw(halo)
    for r in range(520, 0, -10):
        hd.ellipse([SIZE / 2 - r, SIZE / 2 - r, SIZE / 2 + r, SIZE / 2 + r], fill=int(70 * (1 - r / 520)))
    icon.paste(Image.new('RGB', (SIZE, SIZE), (60, 32, 130)), (0, 0), halo.filter(ImageFilter.GaussianBlur(40)))

    burger = art.draw_hamburger(9, 0)
    ship = art.draw_blaster(22)
    bw = int(SIZE * 0.72)
    bh = int(burger.height * bw / burger.width)
    icon.alpha_composite(burger.resize((bw, bh), Image.LANCZOS), ((SIZE - bw) // 2, int(SIZE * 0.14)))
    shw = int(SIZE * 0.34)
    shh = int(ship.height * shw / ship.width)
    icon.alpha_composite(ship.resize((shw, shh), Image.LANCZOS), ((SIZE - shw) // 2, int(SIZE * 0.70)))

    aset = os.path.join(ROOT, 'Assets', 'Assets.xcassets', 'AppIcon.appiconset')
    os.makedirs(aset, exist_ok=True)
    icon.convert('RGB').save(os.path.join(aset, 'icon-1024.png'))
    json.dump({'images': [{'idiom': 'universal', 'platform': 'ios', 'size': '1024x1024',
                           'filename': 'icon-1024.png'}],
               'info': {'author': 'xcode', 'version': 1}},
              open(os.path.join(aset, 'Contents.json'), 'w'), indent=2)
    # prova em 120 px (o que aparece na tela inicial)
    os.makedirs(os.path.join(ROOT, 'docs'), exist_ok=True)
    icon.convert('RGB').resize((120, 120), Image.LANCZOS).save(os.path.join(ROOT, 'docs', 'icon-120.png'))
    accent = os.path.join(ROOT, 'Assets', 'Assets.xcassets', 'AccentColor.colorset')
    os.makedirs(accent, exist_ok=True)
    json.dump({'colors': [{'idiom': 'universal', 'color': {'color-space': 'srgb',
                                                           'components': {'red': '0.490', 'green': '0.976',
                                                                          'blue': '1.000', 'alpha': '1.000'}}}],
               'info': {'author': 'xcode', 'version': 1}},
              open(os.path.join(accent, 'Contents.json'), 'w'), indent=2)
    print('icone:', os.path.join(aset, 'icon-1024.png'))

if __name__ == '__main__':
    main()
