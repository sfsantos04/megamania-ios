#!/usr/bin/env python3
"""Testa HF Spaces (gradio) candidatos para gerar imagem sem chave."""
import json, sys, time, urllib.request

CANDIDATES = [
    ('multimodalart-flux-1-merged', '/infer'),
    ('ameerazam08-flux-1-dev', '/infer'),
    ('kingnish-realtime-flux', '/generate_image'),
    ('black-forest-labs-flux-1-dev', '/infer'),
    ('prithivmlmods-flux-lora-dlc', '/infer'),
    ('mukaist-black-forest-labs-flux-1-schnell', '/infer'),
]


def get(url, timeout=30, data=None, headers=None):
    h = {'User-Agent': 'Mozilla/5.0'}
    if headers:
        h.update(headers)
    req = urllib.request.Request(url, data=data, headers=h)
    with urllib.request.urlopen(req, timeout=timeout) as r:
        return r.read()


def test(sub, ep):
    base = f'https://{sub}.hf.space'
    try:
        info = json.loads(get(base + '/gradio_api/info', 25))
    except Exception as e:
        print('  info fail', sub, str(e)[:60])
        return False
    eps = info.get('named_endpoints', {})
    match = [k for k in eps if k == ep] or list(eps.keys())[:1]
    if not match:
        print('  sem endpoint', sub, list(eps.keys())[:5])
        return False
    epk = match[0]
    params = eps[epk]['parameters']
    print(' ', sub, epk, [(p.get('parameter_name'), p.get('component')) for p in params][:6])
    vals = []
    for p in params:
        t = p.get('type', {})
        comp = p.get('component')
        if p.get('parameter_default') is not None:
            vals.append(p['parameter_default'])
        elif comp == 'Textbox':
            vals.append('a glossy 3D red apple, 3D game asset, on flat pure magenta background')
        elif comp == 'Slider':
            vals.append(t.get('minimum', 0) if isinstance(t.get('minimum', 0), (int, float)) else 0)
        elif comp == 'Checkbox':
            vals.append(False)
        else:
            vals.append(None)
    payload = {'data': vals}
    try:
        r = json.loads(get(base + f'/gradio_api/call{epk}', 60, json.dumps(payload).encode(),
                           {'Content-Type': 'application/json'}))
        eid = r.get('event_id')
        print('   eid', eid)
        if not eid:
            return False
        txt = get(base + f'/gradio_api/call{epk}/{eid}', 120).decode('utf-8', 'replace')
        print('   sse', txt[:300].replace('\n', ' | '))
        return 'event: complete' in txt
    except Exception as e:
        print('  call fail', sub, str(e)[:80])
        return False


if __name__ == '__main__':
    for sub, ep in CANDIDATES:
        print('==', sub)
        if test(sub, ep):
            print('WORKS', sub, ep)
