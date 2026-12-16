#!/usr/bin/env python3
"""Gera a arte AI (FLUX.1-schnell via HF Space) dos inimigos e da nave.

Salva ref/ai/ai_<id>[_<k>].png. Uso: gen_ai_sprites.py [ids...]
"""
import os, sys, time
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import flux_gen

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
OUT = os.path.join(ROOT, 'ref', 'ai')
os.makedirs(OUT, exist_ok=True)

STYLE = ", 3D game asset, glossy, vibrant, centered, isolated on a flat solid pure magenta background, studio lighting, no text, no watermark"

PROMPTS = {
    0: "a cartoon hamburger with sesame seed bun, wavy lettuce, melted cheese and grilled beef patty" + STYLE,
    1: "a round golden chocolate chip cookie" + STYLE,
    2: "a cute cartoon green beetle bug seen from above, shiny shell, six legs" + STYLE,
    3: "a car tire with shiny chrome rim and bolts, seen from the front side" + STYLE,
    4: "a faceted sparkling blue diamond gem" + STYLE,
    5: "a clothes steam iron, light blue metal body with handle, seen from the side" + STYLE,
    6: "a formal silk bow tie, silver violet satin, symmetric" + STYLE,
    7: "a white six sided die with black pips, slight 3/4 view" + STYLE,
    8: "a sleek sci-fi spaceship fighter seen from above, silver blue hull, glowing cyan engines, twin cannons" + STYLE,
}


def main():
    ids = [int(a) for a in sys.argv[1:]] or list(range(9))
    for sid in ids:
        for k in range(2 if sid in (2, 5, 6, 8) else 1):
            dst = os.path.join(OUT, f"ai_{sid}.png" if k == 0 else f"ai_{sid}_{k}.png")
            if os.path.exists(dst) and os.path.getsize(dst) > 8000:
                continue
            prompt = PROMPTS[sid] + (", slightly tilted" if k else "")
            for attempt in range(3):
                try:
                    flux_gen.gen(prompt, dst, seed=700 + sid * 13 + k * 101)
                    break
                except Exception as e:
                    print('retry', sid, k, str(e)[:100], flush=True)
                    time.sleep(4)
            time.sleep(1)


if __name__ == '__main__':
    main()
