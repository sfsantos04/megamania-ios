#!/usr/bin/env python3
"""Gera os sprites (PNG) a partir dos bitmaps 8 px extraidos do ROM + arte ilustrada.

Para cada inimigo (id 0..7) e cada frame de animacao:
  docs/sprites/e_<id>_<frame>.png   -> ilustracao na caixa 8 x h TIA (PAD de 1 px em volta)
  docs/sprites/c_<id>_<frame>_<k>.png -> chunk de 4 linhas (ondas impares)
  Assets/Assets.xcassets/Sprite_<id>_<frame>.imageset e Chunk_<id>_<frame>_<k>.imageset
Tambem gera a nave (BlasterGraphics) e a folha de contato docs/sprites_sheet.png.
"""
import json, os, sys
from PIL import Image, ImageDraw, ImageFilter

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(ROOT, 'scripts'))
import art

PX = art.PX
PAD = art.PAD


def add_glow(img, color):
    base = Image.new('RGBA', img.size, (0, 0, 0, 0))
    alpha = img.split()[3].filter(ImageFilter.GaussianBlur(0.55 * PX))
    base.paste(Image.new('RGB', img.size, color), (0, 0), alpha.point(lambda v: v // 2))
    base.alpha_composite(img)
    return base


def crop_chunk(full, ch):
    """Recorta as linhas TIA [4*ch, 4*ch+4) da ilustracao, mantendo o PAD."""
    box = (PAD * PX, (PAD + 4 * ch) * PX, (PAD + 8) * PX, (PAD + 4 * ch + 4) * PX)
    piece = full.crop(box)
    w, h = (8 + 2 * PAD) * PX, (4 + 2 * PAD) * PX
    out = Image.new('RGBA', (w, h), (0, 0, 0, 0))
    out.alpha_composite(piece, (PAD * PX, PAD * PX))
    return out


def save_imageset(asset_dir, name, img):
    iset = os.path.join(asset_dir, f'{name}.imageset')
    os.makedirs(iset, exist_ok=True)
    img.save(os.path.join(iset, f'{name}.png'))
    with open(os.path.join(iset, 'Contents.json'), 'w') as f:
        json.dump({'images': [{'idiom': 'universal', 'filename': f'{name}.png', 'scale': '3x'}],
                   'info': {'author': 'xcode', 'version': 1}}, f, indent=2)


def main():
    data = json.load(open(os.path.join(ROOT, 'tools', 'sprites.json')))
    sp_dir = os.path.join(ROOT, 'docs', 'sprites')
    os.makedirs(sp_dir, exist_ok=True)
    asset_dir = os.path.join(ROOT, 'Assets', 'Assets.xcassets')
    os.makedirs(asset_dir, exist_ok=True)
    n = 0
    for sid_str, frames in data['sprites'].items():
        sid = int(sid_str)
        for k, fr in enumerate(frames):
            img = art.draw_enemy(sid, k, fr['h'])
            img.save(os.path.join(sp_dir, f'e_{sid}_{k}.png'))
            save_imageset(asset_dir, f'Sprite_{sid}_{k}', img)
            n += 1
            for ch in range(4):
                cimg = crop_chunk(img, ch)
                cimg.save(os.path.join(sp_dir, f'c_{sid}_{k}_{ch}.png'))
                save_imageset(asset_dir, f'Chunk_{sid}_{k}_{ch}', cimg)
                n += 1
    ship = art.draw_blaster(len(data['blaster']))
    ship.save(os.path.join(sp_dir, 'ship.png'))
    save_imageset(asset_dir, 'Ship', ship)
    n += 1
    print(f'{n} imagens geradas em {sp_dir} e {asset_dir}')

    sheet = Image.new('RGBA', (1500, 900), (10, 6, 24, 255))
    x = y = 20
    maxh = 0
    for sid in range(8):
        frames = data['sprites'][str(sid)]
        for k in range(len(frames)):
            im = Image.open(os.path.join(sp_dir, f'e_{sid}_{k}.png'))
            s = 128.0 / im.height
            im = im.resize((int(im.width * s), 128), Image.LANCZOS)
            if x + im.width > 1480:
                x = 20
                y += maxh + 16
                maxh = 0
            sheet.alpha_composite(im, (x, y))
            x += im.width + 10
            maxh = max(maxh, 128)
    sh = Image.open(os.path.join(sp_dir, 'ship.png'))
    s = 128.0 / sh.height
    sh = sh.resize((int(sh.width * s), 128), Image.LANCZOS)
    if x + sh.width > 1480:
        x = 20
        y += maxh + 16
    sheet.alpha_composite(sh, (x, y))
    sheet.save(os.path.join(ROOT, 'docs', 'sprites_sheet.png'))
    print('folha de contato: docs/sprites_sheet.png')


if __name__ == '__main__':
    main()
