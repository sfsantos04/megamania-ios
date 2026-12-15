#!/usr/bin/env python3
"""Extrai sprites (bitmaps 8 px) e tabelas do disassembly do Megamania (Atari 2600).

Fonte: milnak/atari-vcs-disassembly, "Megamania (1982) (Activision) - Dennis Debro.asm".
Gera tools/sprites.json consumido por make_sprites.py (PNGs) e pelo render de preview.
"""
import json, os, sys
sys.path.insert(0, os.path.dirname(__file__))
from scan_asm import blocks, parse_bytes

SPRITE_SRC = {
    0: ['Hamburgers_0', 'Hamburgers_1', 'Hamburgers_2'],
    1: ['Cookies_0', 'Cookies_1', 'Cookies_2'],
    2: ['Bugs_0', 'Bugs_1', 'Bugs_2'],
    3: ['RadialTires_0', 'RadialTires_1', 'RadialTires_2'],
    4: ['Diamonds_0', 'Diamonds_1', 'Diamonds_2', 'Diamonds_3'],
    5: ['SteamIrons_0', 'SteamIrons_1', 'SteamIrons_2'],
    6: ['BowTies_0', 'BowTies_1', 'BowTies_2', 'BowTies_3'],
    7: ['SpaceDice'],
}
SPACE_DICE_FACES = 3          # SpaceDice = 3 dados de 11 linhas
SPACE_DICE_H = 11


def rows_of(label):
    b, ok = parse_bytes(blocks[label])
    assert ok, f'label com expressao nao suportada: {label}'
    return b


def main():
    out = {'sprites': {}, 'blaster': rows_of('BlasterGraphics'),
           'digits': [rows_of(n) for n in ['zero','one','two','three','four','five','six','seven','eight','nine']]}
    for sid, labels in SPRITE_SRC.items():
        frames = []
        for lab in labels:
            r = rows_of(lab)
            if sid == 7:
                # 33 linhas = 3 faces de dado de 11 linhas
                assert len(r) == SPACE_DICE_FACES * SPACE_DICE_H, len(r)
                for k in range(SPACE_DICE_FACES):
                    chunk = r[k * SPACE_DICE_H:(k + 1) * SPACE_DICE_H]
                    frames.append({'label': f'{lab}_{k}', 'h': len(chunk), 'rows': chunk})
            else:
                frames.append({'label': lab, 'h': len(r), 'rows': r})
        out['sprites'][str(sid)] = frames

    out['tables'] = {
        'scores_bcd': [0x20, 0x30, 0x40, 0x50, 0x60, 0x70, 0x80, 0x90, 0x90],
        'names': ['HAMBURGER', 'COOKIES', 'BUGS', 'RADIAL TIRES', 'DIAMONDS',
                  'STEAM IRONS', 'BOW TIES', 'SPACE DICE'],
        'energy_max': 83,
        'energy_tick_frames': 32,
        'h_kernel': 144,
        'sections': 6,
        'h_odd_enemy_waves': 12,
        'h_even_enemy_waves': 9,
        'mega_cycle': 8,
    }
    dst = os.path.join(os.path.dirname(__file__), 'sprites.json')
    with open(dst, 'w') as f:
        json.dump(out, f, indent=1)
    print('escrito', dst)
    for sid, fr in out['sprites'].items():
        print(' id', sid, [(f['label'], f['h']) for f in fr])
    print(' blaster rows', len(out['blaster']), 'digits', len(out['digits']))


if __name__ == '__main__':
    main()
