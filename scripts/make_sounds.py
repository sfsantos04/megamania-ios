#!/usr/bin/env python3
"""Sintetiza os sons do Megamania (Atari 2600) a partir das rotinas do ROM.

Fonte: ref/megamania.asm
  - missil do jogador (canal 0): AUDV0=4, AUDC0=15, AUDF0=(missileY>>3), y sobe 4/frame
  - inimigo destruido (canal 1): destroyedEnemySoundValue=32; por frame dec,
    AUDV1=(v>>1)&15, AUDF1 = 31 se ((v>>1)&1) senao 0, AUDC1=7
  - morte do jogador: timer 32..0 (dec a cada 4 frames):
    vol = ((x<16 ? x : x^31)>>1); AUDC alterna 8/15 por frame; AUDF=0
  - reset de energia (inicio de onda): energy 0..83, por frame AUDV0=4, AUDC0=8,
    AUDF0=((energy>>2)^0xFF)&31
  - bonus de energia: a cada 2 frames AUDV0=4, AUDC0=12, AUDF0=((energy&15)^0xFF)&31

Modelo do audio do TIA: relogio de 31400 Hz, divisores e LFSRs (4/5/9 bits).
Gera Audio/<nome>.wav (mono 16 bits, 31400 Hz).
"""
import math, os, struct, wave

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
OUT = os.path.join(ROOT, 'Audio')
RATE = 31400
FRAME = RATE / 60.0

DIV = [1, 1, 15, 1, 2, 2, 31, 1, 1, 1, 2, 2, 6, 6, 93, 6]
POLY = [1, 4, 4, 5, 2, 2, 4, 5, 9, 5, 5, 1, 4, 4, 4, 5]
TAPS = {4: 0b1001, 5: 0b10100, 9: 0b100001000}


class Tia:
    def __init__(self):
        self.lfsr = {4: 0xF, 5: 0x1F, 9: 0x1FF}

    def step_lfsr(self, bits):
        v = self.lfsr[bits]
        tap = TAPS[bits]
        x = v & tap
        # paridade
        p = bin(x).count('1') & 1
        v = (v >> 1) | (p << (bits - 1))
        if v == 0:
            v = 1 << (bits - 1)
        self.lfsr[bits] = v
        return v & 1


def render(events, nframes, fade=0.0):
    """events: lista de (frame, audc, audf, audv). Gera amostras int16."""
    tia = Tia()
    chans = [{'audc': 0, 'audf': 0, 'audv': 0, 'cnt': 0, 'sq': 0, 'bit': 0} for _ in range(2)]
    ev = sorted(events, key=lambda e: (e[0], e[1]))
    idx = 0
    total = int(round(nframes * FRAME))
    out = []
    per_frame = FRAME
    for n in range(total):
        fr = int(n / per_frame)
        while idx < len(ev) and ev[idx][0] <= fr:
            _, ch, audc, audf, audv = ev[idx]
            c = chans[ch]
            c['audc'] = audc & 0x0F
            c['audf'] = audf & 0x1F
            c['audv'] = audv & 0x0F
            c['cnt'] = 0
            idx += 1
        s = 0.0
        for c in chans:
            if c['audv'] == 0 or c['audc'] == 0:
                continue
            div = DIV[c['audc']]
            poly = POLY[c['audc']]
            period = (c['audf'] + 1) * div
            c['cnt'] += 1
            if c['cnt'] >= period:
                c['cnt'] = 0
                if poly == 2:
                    c['sq'] ^= 1
                elif poly == 1:
                    c['bit'] = 1
                else:
                    c['bit'] = tia.step_lfsr(poly)
            v = c['sq'] if poly == 2 else c['bit']
            s += c['audv'] * (1.0 if v else 0.0)
        out.append(int(max(-1.0, min(1.0, (s / 15.0 * 0.5 - 0.25) * 0.9)) * 32767) if s > 0 else 0)
    # fade final curto para nao estalar
    nf = int(fade * RATE)
    for i in range(min(nf, len(out))):
        out[-1 - i] = int(out[-1 - i] * (i / max(1, nf)))
    return out


def write_wav(name, samples):
    path = os.path.join(OUT, name + '.wav')
    with wave.open(path, 'wb') as w:
        w.setnchannels(1)
        w.setsampwidth(2)
        w.setframerate(RATE)
        w.writeframes(b''.join(struct.pack('<h', s) for s in samples))
    rms = math.sqrt(sum(s * s for s in samples) / max(1, len(samples)))
    peak = max(abs(s) for s in samples) if samples else 0
    print(f'{name}: {len(samples)} amostras ({len(samples)/RATE:.2f}s) peak={peak} rms={rms:.0f}')
    return path


def main():
    os.makedirs(OUT, exist_ok=True)

    # 1) missil do jogador: y = 17, +4 por frame ate 146; AUDF = y>>3, AUDC 15, vol 4
    ev = []
    y = 17
    fr = 0
    while y < 146:
        ev.append((fr, 0, 15, y >> 3, 4))
        y += 4
        fr += 1
    ev.append((fr, 0, 15, 0, 0))
    write_wav('fire', render(ev, fr + 2, fade=0.01))

    # 2) inimigo destruido: 32 frames (v de 31 a 0)
    ev = []
    for i, fr in enumerate(range(32)):
        v = 31 - i
        aud = (v >> 1) & 15
        f = 31 if (aud & 1) else 0
        ev.append((fr, 1, 7, f, aud))
    ev.append((33, 1, 7, 0, 0))
    write_wav('kill', render(ev, 35, fade=0.01))

    # 3) morte do jogador: timer 32..0, dec a cada 4 frames, AUDC 8/15
    ev = []
    timer = 32
    for fr in range(32 * 4 + 4):
        if fr % 4 == 0:
            timer -= 1
        x = timer & 0x1F
        vol = (((x if x < 16 else x ^ 0x1F)) >> 1) & 15
        audc = 8 if (fr % 2 == 0) else 15
        ev.append((fr, 0, audc, 0, vol))
    ev.append((32 * 4 + 4, 0, 8, 0, 0))
    write_wav('death', render(ev, 32 * 4 + 6, fade=0.02))

    # 4) reset de energia: e 0..83, AUDC 8, vol 4, AUDF=((e>>2)^0xFF)&31
    ev = []
    for e in range(84):
        ev.append((e, 0, 8, ((e >> 2) ^ 0xFF) & 31, 4))
    ev.append((84, 0, 8, 0, 0))
    write_wav('wave_start', render(ev, 86, fade=0.02))

    # 5) bonus de energia: a cada 2 frames, AUDC 12, vol 4, AUDF=((e&15)^0xFF)&31
    ev = []
    fr = 0
    for e in range(83, -1, -1):
        ev.append((fr, 0, 12, ((e & 15) ^ 0xFF) & 31, 4))
        fr += 2
    ev.append((fr, 0, 12, 0, 0))
    write_wav('bonus', render(ev, fr + 2, fade=0.02))


if __name__ == '__main__':
    main()
