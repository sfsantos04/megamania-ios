#!/usr/bin/env python3
"""Busca candidatos de arte no Pollinations (gerador de imagem grátis, sem chave).

Salva ref/ai/<id>_<k>.jpg. Uso: fetch_ai.py [n_por_id]
"""
import os, sys, time, urllib.parse, urllib.request
from concurrent.futures import ThreadPoolExecutor

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
OUT = os.path.join(ROOT, 'ref', 'ai')
os.makedirs(OUT, exist_ok=True)

PROMPTS = {
    0: "3D game asset of a cartoon hamburger with sesame seed bun, lettuce, molten cheese and beef patty, glossy, vibrant, centered, isolated on a flat solid pure magenta background, studio lighting, no text",
    1: "3D game asset of a round chocolate chip cookie, golden baked, glossy, vibrant, centered, isolated on a flat solid pure magenta background, studio lighting, no text",
    2: "3D game asset of a cute cartoon green beetle bug, shiny shell, glossy, vibrant, centered, isolated on a flat solid pure magenta background, studio lighting, no text",
    3: "3D game asset of a car tire with shiny chrome rim, glossy rubber, vibrant, centered, isolated on a flat solid pure magenta background, studio lighting, no text",
    4: "3D game asset of a faceted blue diamond gem, sparkling, glossy, vibrant, centered, isolated on a flat solid pure magenta background, studio lighting, no text",
    5: "3D game asset of a clothes steam iron, metallic light blue body, glossy, vibrant, centered, isolated on a flat solid pure magenta background, studio lighting, no text",
    6: "3D game asset of a formal silk bow tie, silver violet, glossy, vibrant, centered, isolated on a flat solid pure magenta background, studio lighting, no text",
    7: "3D game asset of a white six sided die with black pips, glossy, vibrant, centered, isolated on a flat solid pure magenta background, studio lighting, no text",
    8: "3D game asset of a sleek sci-fi spaceship fighter seen from above, metallic silver blue hull, glowing cyan engines, centered, isolated on a flat solid pure magenta background, studio lighting, no text",
}

def fetch(sid, k, n):
    q = PROMPTS[sid]
    variants = ["", ", octane render, high detail, crisp edges", ", cartoonish proportions, thick silhouette, game icon", ", dramatic rim light, highly detailed"]
    prompt = q + variants[k % len(variants)]
    seed = 1000 + sid * 17 + k * 7
    dst = os.path.join(OUT, f'{sid}_{k}.jpg')
    if os.path.exists(dst) and os.path.getsize(dst) > 8000:
        return dst
    for model in ('flux', ''):
        url = ('https://image.pollinations.ai/prompt/' + urllib.parse.quote(prompt)
               + f'?width=1024&height=1024&nologo=true&seed={seed}' + (f'&model={model}' if model else ''))
        try:
            req = urllib.request.Request(url, headers={'User-Agent': 'Mozilla/5.0'})
            with urllib.request.urlopen(req, timeout=150) as r:
                data = r.read()
            if len(data) > 8000 and data[:2] == b'\xff\xd8' or data[:4] == b'\x89PNG':
                open(dst, 'wb').write(data)
                print('ok', sid, k, model or 'default', len(data), flush=True)
                return dst
            print('bad bytes', sid, k, len(data), flush=True)
        except Exception as e:
            print('err', sid, k, model or 'default', str(e)[:80], flush=True)
        time.sleep(2)
    return None

def main():
    n = int(sys.argv[1]) if len(sys.argv) > 1 else 3
    jobs = [(sid, k) for sid in range(9) for k in range(n)]
    with ThreadPoolExecutor(max_workers=3) as ex:
        list(ex.map(lambda a: fetch(a[0], a[1], n), jobs))
    got = [f for f in os.listdir(OUT) if f.endswith('.jpg')]
    print('total', len(got))

if __name__ == '__main__':
    main()
