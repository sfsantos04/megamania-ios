#!/usr/bin/env python3
"""Fica tentando gerar a arte AI que falta (quota do HF Space e por IP/tempo).

Loop: para cada id sem ref/ai/ai_<id>.png, tenta de novo a cada ~40 s.
Quando sai, roda scripts/ai_sprites.py <id> para atualizar os sprites do jogo.
"""
import os, subprocess, sys, time
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import flux_gen
from gen_ai_sprites import PROMPTS, OUT

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))

def have(sid):
    return any(os.path.exists(os.path.join(OUT, n)) for n in (f'ai_{sid}.png', f'ai_{sid}_1.png'))

def main():
    for rnd in range(60):                       # ~40 min
        missing = [i for i in range(9) if not have(i)]
        if not missing:
            print('todos gerados', flush=True)
            return
        for sid in missing:
            dst = os.path.join(OUT, f'ai_{sid}.png')
            for attempt in range(2):
                try:
                    flux_gen.gen(PROMPTS[sid], dst, seed=700 + sid * 13 + rnd * 7)
                    subprocess.run([sys.executable, os.path.join(ROOT, 'scripts', 'ai_sprites.py'), str(sid)], check=False)
                    break
                except Exception as e:
                    print(time.strftime('%H:%M:%S'), 'fail', sid, str(e)[:70], flush=True)
                    time.sleep(20)
            time.sleep(8)
        time.sleep(40)
    print('desisti', flush=True)

if __name__ == '__main__':
    main()
