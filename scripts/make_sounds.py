#!/usr/bin/env python3
"""Sons do Megamania gerados com o modelo exato do audio do TIA (canais 0 e 1).

O sintetizador abaixo e um porte fiel de AudioChannel::phase0/phase1 e
Audio::mixingTableEntry do Stella (fonte publica): mesmo divisor de frequencia,
contador de pulso de 5 bits, LFSR de ruido de 4 bits, realimentacao por AUDC e
saida = (pulseCounter & 1) * AUDV, amostrada 31440 vezes por segundo (2 fases
por scanline). Os valores de AUDC/AUDF/AUDV e a temporizacao por frame vem das
rotinas do ROM (ref/megamania.asm):
  - missil do jogador (canal 0): AUDV0=4, AUDC0=15, AUDF0=(missileY>>3)
  - inimigo destruido (canal 1): AUDC1=7, AUDV1=(v>>1)&15, AUDF1=31/0 alternado
  - morte do jogador: AUDC alterna 8/15 por frame, volume em cunha
  - reset de energia (inicio de onda): AUDC0=8, AUDV0=4, AUDF0=((e>>2)^0xFF)&31
  - bonus de energia: AUDC0=12, AUDV0=4, AUDF0=((e&15)^0xFF)&31

Gera Audio/<nome>.wav (mono 16 bits, 31440 Hz).
"""
import math, os, struct, wave

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
OUT = os.path.join(ROOT, 'Audio')
RATE = 31440
TICKS_PER_FRAME = RATE // 60          # 524
R_MAX = 30.0
R = 1.0


def mix_entry(v, vmax):
    if v == 0:
        return 0
    return int(math.floor(0x7fff * v / vmax * (R_MAX + R * vmax) / (R_MAX + R * v)))


MIX_SUM = [mix_entry(v, 0x1e) for v in range(0x1f)]


class AudioChannel:
    __slots__ = ('audc', 'audf', 'audv', 'clock_enable', 'noise_feedback',
                 'noise_bit4', 'pulse_hold', 'div_counter', 'pulse_counter', 'noise_counter')

    def __init__(self):
        self.audc = self.audf = self.audv = 0
        self.clock_enable = False
        self.noise_feedback = False
        self.noise_bit4 = False
        self.pulse_hold = False
        self.div_counter = 0
        self.pulse_counter = 0
        self.noise_counter = 0

    def phase0(self):
        if self.clock_enable:
            self.noise_bit4 = bool(self.noise_counter & 0x01)
            a = self.audc & 0x03
            if a == 0 or a == 1:
                self.pulse_hold = False
            elif a == 2:
                self.pulse_hold = (self.noise_counter & 0x1e) != 0x02
            else:
                self.pulse_hold = not self.noise_bit4

            if a == 0:
                self.noise_feedback = bool(
                    ((self.pulse_counter ^ self.noise_counter) & 0x01)
                    or not (self.noise_counter or self.pulse_counter != 0x0a)
                    or not (self.audc & 0x0c))
            else:
                self.noise_feedback = bool(
                    (((1 if (self.noise_counter & 0x04) else 0) ^ (self.noise_counter & 0x01)))
                    or self.noise_counter == 0)

        self.clock_enable = self.div_counter == self.audf
        if self.div_counter == self.audf or self.div_counter == 0x1f:
            self.div_counter = 0
        else:
            self.div_counter += 1

    def phase1(self):
        if not self.clock_enable:
            return
        pc = self.pulse_counter
        feedback = False
        hi = self.audc >> 2
        if hi == 0:
            feedback = bool(((1 if (pc & 0x02) else 0) ^ (pc & 0x01))
                            and pc != 0x0a and (self.audc & 0x03))
        elif hi == 1:
            feedback = not (pc & 0x08)
        elif hi == 2:
            feedback = not self.noise_bit4
        elif hi == 3:
            feedback = not ((pc & 0x02) or not (pc & 0x0e))

        self.noise_counter >>= 1
        if self.noise_feedback:
            self.noise_counter |= 0x10

        if not self.pulse_hold:
            self.pulse_counter = (~(pc >> 1)) & 0x07
            if feedback:
                self.pulse_counter |= 0x08

    def volume(self):
        return (self.pulse_counter & 0x01) * self.audv


def render(events, nframes, tail_frames=1):
    """events: (frame, canal, audc|None, audf|None, audv|None)"""
    ch = [AudioChannel(), AudioChannel()]
    ev = sorted(events, key=lambda e: (e[0], e[1]))
    idx = 0
    out = []
    for fr in range(nframes + tail_frames):
        while idx < len(ev) and ev[idx][0] <= fr:
            _, c, audc, audf, audv = ev[idx]
            k = ch[c]
            if audc is not None:
                k.audc = audc & 0x0F
            if audf is not None:
                k.audf = audf & 0x1F
            if audv is not None:
                k.audv = audv & 0x0F
            idx += 1
        for _ in range(TICKS_PER_FRAME):
            ch[0].phase0()
            ch[1].phase0()
            ch[0].phase1()
            ch[1].phase1()
            v = ch[0].volume() + ch[1].volume()
            out.append(MIX_SUM[v] if v < 0x1f else MIX_SUM[0x1e])
    nf = int(RATE * 0.008)
    for i in range(min(nf, len(out))):
        out[-1 - i] = int(out[-1 - i] * (i / max(1, nf)))
    return out


def write_wav(name, samples):
    path = os.path.join(OUT, name + '.wav')
    with wave.open(path, 'wb') as w:
        w.setnchannels(1)
        w.setsampwidth(2)
        w.setframerate(RATE)
        w.writeframes(b''.join(struct.pack('<h', max(-32768, min(32767, s))) for s in samples))
    rms = math.sqrt(sum(s * s for s in samples) / max(1, len(samples)))
    print(f'{name}: {len(samples)} amostras ({len(samples)/RATE:.2f}s) peak={max(abs(s) for s in samples)} rms={rms:.0f}')
    return path


def main():
    os.makedirs(OUT, exist_ok=True)

    # 1) missil do jogador
    ev = [(0, 0, 15, None, 4)]
    y = 17
    fr = 0
    while y < 146:
        ev.append((fr, 0, None, y >> 3, None))
        y += 4
        fr += 1
    ev.append((fr, 0, None, None, 0))
    write_wav('fire', render(ev, fr))

    # 2) inimigo destruido
    ev = [(0, 1, 7, None, None)]
    for i in range(32):
        v = 31 - i
        aud = (v >> 1) & 0x0F
        freq = 0x1F if (aud & 1) else 0
        ev.append((i, 1, None, freq, aud))
    ev.append((32, 1, None, 0, 0))
    write_wav('kill', render(ev, 33))

    # 3) morte do jogador
    ev = []
    timer = 32
    for fr in range(32 * 4 + 4):
        if fr % 4 == 0:
            timer -= 1
        x = timer & 0x1F
        vol = ((x if x < 16 else x ^ 0x1F) >> 1) & 0x0F
        audc = 8 if (fr % 2 == 0) else 15
        ev.append((fr, 0, audc, 0, vol))
    ev.append((32 * 4 + 4, 0, None, None, 0))
    write_wav('death', render(ev, 32 * 4 + 5))

    # 4) reset de energia (inicio de onda)
    ev = [(0, 0, 8, None, 4)]
    for e in range(84):
        ev.append((e, 0, None, ((e >> 2) ^ 0xFF) & 0x1F, 4))
    ev.append((84, 0, None, None, 0))
    write_wav('wave_start', render(ev, 85))

    # 5) bonus de energia
    ev = [(0, 0, 12, None, 4)]
    fr = 0
    for e in range(83, -1, -1):
        ev.append((fr, 0, None, ((e & 0x0F) ^ 0xFF) & 0x1F, None))
        fr += 2
    ev.append((fr, 0, None, None, 0))
    write_wav('bonus', render(ev, fr))


if __name__ == '__main__':
    main()
