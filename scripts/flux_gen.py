#!/usr/bin/env python3
"""Gera arte no HF Space FLUX.1-schnell (gradio, sem chave) e salva JPG/PNG.

uso: flux_gen.py "<prompt>" <saida> [seed] [w] [h]
"""
import json, sys, time, urllib.request

BASE = 'https://black-forest-labs-flux-1-schnell.hf.space'


def post(url, payload, timeout=90):
    req = urllib.request.Request(url, data=json.dumps(payload).encode(),
                                 headers={'Content-Type': 'application/json', 'User-Agent': 'Mozilla/5.0'})
    with urllib.request.urlopen(req, timeout=timeout) as r:
        return r.read().decode()


def gen(prompt, out, seed=0, w=1024, h=1024, steps=4):
    eid = json.loads(post(BASE + '/gradio_api/call/infer',
                          {'data': [prompt, seed, False, w, h, steps]}, timeout=60)).get('event_id')
    if not eid:
        raise RuntimeError('sem event_id')
    # SSE
    url = f'{BASE}/gradio_api/call/infer/{eid}'
    req = urllib.request.Request(url, headers={'User-Agent': 'Mozilla/5.0'})
    data_line = None
    for attempt in range(40):
        try:
            with urllib.request.urlopen(req, timeout=150) as r:
                for raw in r:
                    line = raw.decode('utf-8', 'replace').strip()
                    if line.startswith('data:'):
                        data_line = line[5:].strip()
                    if line.startswith('event: error'):
                        raise RuntimeError('evento de erro: ' + (data_line or ''))
                if data_line:
                    break
        except Exception as e:
            if 'evento de erro' in str(e):
                raise
            time.sleep(2)
    if not data_line:
        raise RuntimeError('sem resposta SSE')
    data = json.loads(data_line)
    img = data[0]
    if isinstance(img, dict):
        img_url = img.get('url') or img.get('path')
    else:
        img_url = img
    if img_url.startswith('/'):
        img_url = BASE + img_url
    req = urllib.request.Request(img_url, headers={'User-Agent': 'Mozilla/5.0'})
    with urllib.request.urlopen(req, timeout=120) as r:
        blob = r.read()
    open(out, 'wb').write(blob)
    print('ok', out, len(blob), 'seed', data[1] if len(data) > 1 else '?')
    return out


if __name__ == '__main__':
    prompt = sys.argv[1]
    out = sys.argv[2]
    seed = int(sys.argv[3]) if len(sys.argv) > 3 else 0
    w = int(sys.argv[4]) if len(sys.argv) > 4 else 1024
    h = int(sys.argv[5]) if len(sys.argv) > 5 else 1024
    gen(prompt, out, seed, w, h)
