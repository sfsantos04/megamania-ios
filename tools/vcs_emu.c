/* Emulador minimo de Atari 2600 (6507 + RIOT + TIA audio/IO) para capturar o
 * audio original do Megamania direto do ROM.
 *
 *   vcs_emu <rom.a26> <frames> <fire_frame> <reset_frame> <audio.raw> <events.log> [watch]
 */
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include <math.h>

static uint8_t rom[4096];
static uint8_t ram[128];

/* ---------------- TIA audio (porte de Stella AudioChannel) --------------- */
typedef struct {
    uint8_t audc, audf, audv;
    uint8_t clockEnable, noiseFeedback, noiseBit4, pulseHold;
    uint8_t divCounter, pulseCounter, noiseCounter;
} AChan;

static AChan ach[2];
static int mixsum[31];

static void ac_reset(AChan *c) { memset(c, 0, sizeof(*c)); }

static void ac_phase0(AChan *c)
{
    if (c->clockEnable) {
        c->noiseBit4 = (c->noiseCounter & 1) ? 1 : 0;
        switch (c->audc & 3) {
            case 0: case 1: c->pulseHold = 0; break;
            case 2: c->pulseHold = ((c->noiseCounter & 0x1e) != 0x02) ? 1 : 0; break;
            default: c->pulseHold = c->noiseBit4 ? 0 : 1; break;
        }
        if ((c->audc & 3) == 0) {
            c->noiseFeedback = (uint8_t)((((c->pulseCounter ^ c->noiseCounter) & 1) != 0) ||
                !(c->noiseCounter || c->pulseCounter != 0x0a) || !(c->audc & 0x0c));
        } else {
            c->noiseFeedback = (uint8_t)(((((c->noiseCounter & 0x04) ? 1 : 0) ^ (c->noiseCounter & 1)) != 0) ||
                c->noiseCounter == 0);
        }
    }
    c->clockEnable = (c->divCounter == c->audf) ? 1 : 0;
    if (c->divCounter == c->audf || c->divCounter == 0x1f) c->divCounter = 0; else c->divCounter++;
}

static void ac_phase1(AChan *c)
{
    if (!c->clockEnable) return;
    int feedback = 0;
    uint8_t pc = c->pulseCounter;
    switch (c->audc >> 2) {
        case 0: feedback = (((pc & 0x02) ? 1 : 0) ^ (pc & 0x01)) && pc != 0x0a && (c->audc & 0x03); break;
        case 1: feedback = !(pc & 0x08); break;
        case 2: feedback = !c->noiseBit4; break;
        case 3: feedback = !((pc & 0x02) || !(pc & 0x0e)); break;
    }
    c->noiseCounter >>= 1;
    if (c->noiseFeedback) c->noiseCounter |= 0x10;
    if (!c->pulseHold) {
        c->pulseCounter = (uint8_t)((~(pc >> 1)) & 0x07);
        if (feedback) c->pulseCounter |= 0x08;
    }
}

static int ac_volume(const AChan *c) { return (c->pulseCounter & 0x01) * c->audv; }

/* ------------------------------------------------------------- estado TIA */
static uint8_t vsync_reg;
static uint8_t swcha = 0xFF, swchb = 0x3F, inpt4 = 0x80;
static int frame, frames_target;
static int fire_frame = 60, reset_frame = 6, watch = 0;
static int cyc_line;
static uint64_t cycles;
static int audio_phase, audio_div;
static long sample_count;
static FILE *f_audio, *f_events;

static void apply_input(int f)
{
    swchb = 0x3F;
    swcha = 0xFF;
    inpt4 = 0x80;
    if (f >= reset_frame && f < reset_frame + 4) swchb &= (uint8_t)~0x01;
    if (f >= fire_frame) {
        inpt4 = 0x00;
        int phase = ((f - fire_frame) / 30) % 4;
        if (phase == 1) swcha &= (uint8_t)~0x80;
        if (phase == 3) swcha &= (uint8_t)~0x40;
    }
}

#define ZP(a) (ram[(a) & 0x7F])

static void frame_start(void)
{
    frame++;
    apply_input(frame);
    if (watch && (frame % 60) == 0)
        fprintf(stderr, "f=%d score=%02X%02X%02X wave=%u attack=%u energy=%u px=%u state=%02X lives=%u\n",
                frame, ZP(0xDB), ZP(0xDC), ZP(0xDD), ZP(0xDE), ZP(0xDF), ZP(0xE6), ZP(0xD6), ZP(0xD9), ZP(0x9D));
}

static void push_sample(void)
{
    int v = ac_volume(&ach[0]) + ac_volume(&ach[1]);
    int16_t out = (int16_t)mixsum[v < 31 ? v : 30];
    fwrite(&out, 2, 1, f_audio);
    sample_count++;
}

static void tick_cycle(void)
{
    cycles++;
    if (++audio_div == 38) {
        audio_div = 0;
        if (audio_phase == 0) {
            ac_phase0(&ach[0]);
            ac_phase0(&ach[1]);
            audio_phase = 1;
        } else {
            ac_phase1(&ach[0]);
            ac_phase1(&ach[1]);
            audio_phase = 0;
            push_sample();
        }
    }
    if (++cyc_line >= 76) cyc_line = 0;
}

static int timer_interval = 1, timer_div = 0;
static uint8_t intim = 255, instat = 0;

static void riot_tick(void)
{
    if (++timer_div >= timer_interval) {
        timer_div = 0;
        if (intim == 0) { intim = 255; instat |= 0x80; } else intim--;
    }
}

static uint8_t tia_read(uint8_t a)
{
    if (a == 0x0C) return inpt4;
    if (a == 0x0D) return 0x80;
    return 0x00;
}

static void tia_write(uint8_t a, uint8_t v)
{
    switch (a & 0x3F) {
        case 0x00:
            if (getenv("VCS_DBG")) fprintf(stderr, "VSYNC=%02X prev=%02X frame=%d\n", v, vsync_reg, frame);
            if ((v & 2) && !(vsync_reg & 2)) frame_start();
            vsync_reg = v;
            return;
        case 0x02:
            while (cyc_line != 0) tick_cycle();
            return;
        case 0x15: ach[0].audc = v & 0x0F; break;
        case 0x16: ach[1].audc = v & 0x0F; break;
        case 0x17: ach[0].audf = v & 0x1F; break;
        case 0x18: ach[1].audf = v & 0x1F; break;
        case 0x19: ach[0].audv = v & 0x0F; break;
        case 0x1A: ach[1].audv = v & 0x0F; break;
        default: break;
    }
    if (f_events && a >= 0x15 && a <= 0x1A)
        fprintf(f_events, "%ld %d %u %02X\n", sample_count, frame, (unsigned)a, v);
}

static uint8_t rd(uint16_t a)
{
    if (a >= 0x1000) return rom[a & 0x0FFF];
    if (a < 0x80) return tia_read((uint8_t)(a & 0x3F));   /* TIA espelha em $00-$7F */
    if (a < 0x100) return ram[a & 0x7F];
    if (a >= 0x100 && a < 0x200) return ram[a & 0x7F];   /* pilha espelha a RAM */
    if (a >= 0x280 && a < 0x300) {
        switch (a & 0x2FF) {
            case 0x280: return swcha;
            case 0x282: return swchb;
            case 0x284: return intim;
            case 0x285: return instat;
            default: return 0x00;
        }
    }
    if (a < 0x40) return tia_read((uint8_t)a);
    return 0x00;
}

static void wr(uint16_t a, uint8_t v)
{
    if (a < 0x40) { tia_write((uint8_t)a, v); return; }
    if (a < 0x100) { ram[a & 0x7F] = v; if (getenv("VCS_W") && (a == 0xA1 || a == 0xD9 || a == 0xDE)) fprintf(stderr, "W %02X=%02X f=%d cyc=%llu\n", (unsigned)a, v, frame, (unsigned long long)cycles); return; }
    if (a >= 0x100 && a < 0x200) { ram[a & 0x7F] = v; return; }
    if (a >= 0x280 && a < 0x300) {
        if (getenv("VCS_R")) fprintf(stderr, "RIOT write %04X=%02X cyc=%llu\n", a, v, (unsigned long long)cycles);
        switch (a & 0x2FF) {
            case 0x294: timer_interval = 1; intim = v; timer_div = 0; break;
            case 0x295: timer_interval = 8; intim = v; timer_div = 0; break;
            case 0x296: timer_interval = 64; intim = v; timer_div = 0; if (getenv("VCS_T")) fprintf(stderr, "TIM64T=%02X cyc=%llu\n", v, (unsigned long long)cycles); break;
            case 0x297: timer_interval = 1024; intim = v; timer_div = 0; break;
            default: break;
        }
    }
}

/* ------------------------------------------------------------------ CPU */
#define FC 0x01
#define FZ 0x02
#define FI 0x04
#define FD 0x08
#define FV 0x40
#define FN 0x80

static uint16_t pc;
static uint8_t A, X, Y, SP, P;

static uint8_t fetch8(void) { return rd(pc++); }
static uint16_t fetch16(void) { uint8_t lo = fetch8(); uint8_t hi = fetch8(); return (uint16_t)(lo | (hi << 8)); }
static void push(uint8_t v) { wr((uint16_t)(0x100 + SP), v); SP--; }
static uint8_t pull(void) { SP++; return rd((uint16_t)(0x100 + SP)); }

static void setzn(uint8_t v) { P = (uint8_t)((P & ~(FN | FZ)) | (v & FN) | (v ? 0 : FZ)); }

static uint8_t adc(uint8_t a, uint8_t b)
{
    int c = P & FC, r = a + b + c;
    if ((a ^ r) & (b ^ r) & 0x80) P |= FV; else P &= (uint8_t)~FV;
    if (r > 0xFF) P |= FC; else P &= (uint8_t)~FC;
    r &= 0xFF;
    setzn((uint8_t)r);
    return (uint8_t)r;
}

static uint8_t sbc(uint8_t a, uint8_t b)
{
    int c = P & FC, r = a - b - (1 - c);
    if ((a ^ b) & (a ^ r) & 0x80) P |= FV; else P &= (uint8_t)~FV;
    if (r >= 0) P |= FC; else P &= (uint8_t)~FC;
    r &= 0xFF;
    setzn((uint8_t)r);
    return (uint8_t)r;
}

static void cmp8(uint8_t a, uint8_t b)
{
    if (a >= b) P |= FC; else P &= (uint8_t)~FC;
    setzn((uint8_t)(a - b));
}

static uint8_t asl(uint8_t v) { if (v & 0x80) P |= FC; else P &= (uint8_t)~FC; v <<= 1; setzn(v); return v; }
static uint8_t lsr(uint8_t v) { if (v & 1) P |= FC; else P &= (uint8_t)~FC; v >>= 1; setzn(v); return v; }
static uint8_t rol(uint8_t v) { uint8_t c = (P & FC) ? 1 : 0; if (v & 0x80) P |= FC; else P &= (uint8_t)~FC; v = (uint8_t)((v << 1) | c); setzn(v); return v; }
static uint8_t ror(uint8_t v) { uint8_t c = (P & FC) ? 0x80 : 0; if (v & 1) P |= FC; else P &= (uint8_t)~FC; v = (uint8_t)((v >> 1) | c); setzn(v); return v; }

static uint16_t ea_indx(void) { uint8_t z = (uint8_t)(fetch8() + X); return (uint16_t)(rd(z) | (rd((uint8_t)(z + 1)) << 8)); }
static uint16_t ea_indy(void) { uint8_t z = fetch8(); return (uint16_t)((rd(z) | (rd((uint8_t)(z + 1)) << 8)) + Y); }

static void branch(int cond)
{
    int8_t off = (int8_t)fetch8();
    if (cond) { pc = (uint16_t)(pc + off); }
}

static int step(void)
{
    uint8_t op = fetch8();
    uint16_t ea;
    uint8_t v;

    switch (op) {
        /* --- LDA */
        case 0xA9: A = fetch8(); setzn(A); return 2;
        case 0xA5: A = rd(fetch8()); setzn(A); return 3;
        case 0xB5: A = rd((uint8_t)(fetch8() + X)); setzn(A); return 4;
        case 0xAD: A = rd(fetch16()); setzn(A); return 4;
        case 0xBD: A = rd((uint16_t)(fetch16() + X)); setzn(A); return 4;
        case 0xB9: A = rd((uint16_t)(fetch16() + Y)); setzn(A); return 4;
        case 0xA1: A = rd(ea_indx()); setzn(A); return 6;
        case 0xB1: A = rd(ea_indy()); setzn(A); return 5;
        /* --- LDX */
        case 0xA2: X = fetch8(); setzn(X); return 2;
        case 0xA6: X = rd(fetch8()); setzn(X); return 3;
        case 0xB6: X = rd((uint8_t)(fetch8() + Y)); setzn(X); return 4;
        case 0xAE: X = rd(fetch16()); setzn(X); return 4;
        case 0xBE: X = rd((uint16_t)(fetch16() + Y)); setzn(X); return 4;
        /* --- LDY */
        case 0xA0: Y = fetch8(); setzn(Y); return 2;
        case 0xA4: Y = rd(fetch8()); setzn(Y); return 3;
        case 0xB4: Y = rd((uint8_t)(fetch8() + X)); setzn(Y); return 4;
        case 0xAC: Y = rd(fetch16()); setzn(Y); return 4;
        case 0xBC: Y = rd((uint16_t)(fetch16() + X)); setzn(Y); return 4;
        /* --- STA */
        case 0x85: wr(fetch8(), A); return 3;
        case 0x95: wr((uint8_t)(fetch8() + X), A); return 4;
        case 0x8D: wr(fetch16(), A); return 4;
        case 0x9D: wr((uint16_t)(fetch16() + X), A); return 5;
        case 0x99: wr((uint16_t)(fetch16() + Y), A); return 5;
        case 0x81: wr(ea_indx(), A); return 6;
        case 0x91: wr(ea_indy(), A); return 6;
        case 0x86: wr(fetch8(), X); return 3;
        case 0x96: wr((uint8_t)(fetch8() + Y), X); return 4;
        case 0x8E: wr(fetch16(), X); return 4;
        case 0x84: wr(fetch8(), Y); return 3;
        case 0x94: wr((uint8_t)(fetch8() + X), Y); return 4;
        case 0x8C: wr(fetch16(), Y); return 4;
        /* --- transfers */
        case 0xAA: X = A; setzn(X); return 2;
        case 0x8A: A = X; setzn(A); return 2;
        case 0xA8: Y = A; setzn(Y); return 2;
        case 0x98: A = Y; setzn(A); return 2;
        case 0xBA: X = SP; setzn(X); return 2;
        case 0x9A: SP = X; return 2;
        /* --- stack */
        case 0x48: push(A); return 3;
        case 0x08: push((uint8_t)(P | 0x30)); return 3;
        case 0x68: A = pull(); setzn(A); return 4;
        case 0x28: P = (uint8_t)((pull() & (uint8_t)~0x10) | 0x20); return 4;
        /* --- AND */
        case 0x29: A &= fetch8(); setzn(A); return 2;
        case 0x25: A &= rd(fetch8()); setzn(A); return 3;
        case 0x35: A &= rd((uint8_t)(fetch8() + X)); setzn(A); return 4;
        case 0x2D: A &= rd(fetch16()); setzn(A); return 4;
        case 0x3D: A &= rd((uint16_t)(fetch16() + X)); setzn(A); return 4;
        case 0x39: A &= rd((uint16_t)(fetch16() + Y)); setzn(A); return 4;
        case 0x21: A &= rd(ea_indx()); setzn(A); return 6;
        case 0x31: A &= rd(ea_indy()); setzn(A); return 5;
        /* --- EOR */
        case 0x49: A ^= fetch8(); setzn(A); return 2;
        case 0x45: A ^= rd(fetch8()); setzn(A); return 3;
        case 0x55: A ^= rd((uint8_t)(fetch8() + X)); setzn(A); return 4;
        case 0x4D: A ^= rd(fetch16()); setzn(A); return 4;
        case 0x5D: A ^= rd((uint16_t)(fetch16() + X)); setzn(A); return 4;
        case 0x59: A ^= rd((uint16_t)(fetch16() + Y)); setzn(A); return 4;
        case 0x41: A ^= rd(ea_indx()); setzn(A); return 6;
        case 0x51: A ^= rd(ea_indy()); setzn(A); return 5;
        /* --- ORA */
        case 0x09: A |= fetch8(); setzn(A); return 2;
        case 0x05: A |= rd(fetch8()); setzn(A); return 3;
        case 0x15: A |= rd((uint8_t)(fetch8() + X)); setzn(A); return 4;
        case 0x0D: A |= rd(fetch16()); setzn(A); return 4;
        case 0x1D: A |= rd((uint16_t)(fetch16() + X)); setzn(A); return 4;
        case 0x19: A |= rd((uint16_t)(fetch16() + Y)); setzn(A); return 4;
        case 0x01: A |= rd(ea_indx()); setzn(A); return 6;
        case 0x11: A |= rd(ea_indy()); setzn(A); return 5;
        /* --- BIT */
        case 0x24: v = rd(fetch8()); if ((A & v) == 0) P |= FZ; else P &= (uint8_t)~FZ; P = (uint8_t)((P & 0x3F) | (v & 0xC0)); return 3;
        case 0x2C: v = rd(fetch16()); if ((A & v) == 0) P |= FZ; else P &= (uint8_t)~FZ; P = (uint8_t)((P & 0x3F) | (v & 0xC0)); return 4;
        /* --- ADC */
        case 0x69: A = adc(A, fetch8()); return 2;
        case 0x65: A = adc(A, rd(fetch8())); return 3;
        case 0x75: A = adc(A, rd((uint8_t)(fetch8() + X))); return 4;
        case 0x6D: A = adc(A, rd(fetch16())); return 4;
        case 0x7D: A = adc(A, rd((uint16_t)(fetch16() + X))); return 4;
        case 0x79: A = adc(A, rd((uint16_t)(fetch16() + Y))); return 4;
        case 0x61: A = adc(A, rd(ea_indx())); return 6;
        case 0x71: A = adc(A, rd(ea_indy())); return 5;
        /* --- SBC */
        case 0xE9: A = sbc(A, fetch8()); return 2;
        case 0xE5: A = sbc(A, rd(fetch8())); return 3;
        case 0xF5: A = sbc(A, rd((uint8_t)(fetch8() + X))); return 4;
        case 0xED: A = sbc(A, rd(fetch16())); return 4;
        case 0xFD: A = sbc(A, rd((uint16_t)(fetch16() + X))); return 4;
        case 0xF9: A = sbc(A, rd((uint16_t)(fetch16() + Y))); return 4;
        case 0xE1: A = sbc(A, rd(ea_indx())); return 6;
        case 0xF1: A = sbc(A, rd(ea_indy())); return 5;
        /* --- CMP/CPX/CPY */
        case 0xC9: cmp8(A, fetch8()); return 2;
        case 0xC5: cmp8(A, rd(fetch8())); return 3;
        case 0xD5: cmp8(A, rd((uint8_t)(fetch8() + X))); return 4;
        case 0xCD: cmp8(A, rd(fetch16())); return 4;
        case 0xDD: cmp8(A, rd((uint16_t)(fetch16() + X))); return 4;
        case 0xD9: cmp8(A, rd((uint16_t)(fetch16() + Y))); return 4;
        case 0xC1: cmp8(A, rd(ea_indx())); return 6;
        case 0xD1: cmp8(A, rd(ea_indy())); return 5;
        case 0xE0: cmp8(X, fetch8()); return 2;
        case 0xE4: cmp8(X, rd(fetch8())); return 3;
        case 0xEC: cmp8(X, rd(fetch16())); return 4;
        case 0xC0: cmp8(Y, fetch8()); return 2;
        case 0xC4: cmp8(Y, rd(fetch8())); return 3;
        case 0xCC: cmp8(Y, rd(fetch16())); return 4;
        /* --- INC/DEC */
        case 0xE6: ea = fetch8(); wr(ea, (uint8_t)(rd(ea) + 1)); setzn(rd(ea)); return 5;
        case 0xF6: ea = (uint8_t)(fetch8() + X); wr(ea, (uint8_t)(rd(ea) + 1)); setzn(rd(ea)); return 6;
        case 0xEE: ea = fetch16(); wr(ea, (uint8_t)(rd(ea) + 1)); setzn(rd(ea)); return 6;
        case 0xFE: ea = (uint16_t)(fetch16() + X); wr(ea, (uint8_t)(rd(ea) + 1)); setzn(rd(ea)); return 7;
        case 0xC6: ea = fetch8(); wr(ea, (uint8_t)(rd(ea) - 1)); setzn(rd(ea)); return 5;
        case 0xD6: ea = (uint8_t)(fetch8() + X); wr(ea, (uint8_t)(rd(ea) - 1)); setzn(rd(ea)); return 6;
        case 0xCE: ea = fetch16(); wr(ea, (uint8_t)(rd(ea) - 1)); setzn(rd(ea)); return 6;
        case 0xDE: ea = (uint16_t)(fetch16() + X); wr(ea, (uint8_t)(rd(ea) - 1)); setzn(rd(ea)); return 7;
        case 0xE8: X++; setzn(X); return 2;
        case 0xC8: Y++; setzn(Y); return 2;
        case 0xCA: X--; setzn(X); return 2;
        case 0x88: Y--; setzn(Y); return 2;
        /* --- shifts */
        case 0x0A: A = asl(A); return 2;
        case 0x06: ea = fetch8(); wr(ea, asl(rd(ea))); return 5;
        case 0x16: ea = (uint8_t)(fetch8() + X); wr(ea, asl(rd(ea))); return 6;
        case 0x0E: ea = fetch16(); wr(ea, asl(rd(ea))); return 6;
        case 0x1E: ea = (uint16_t)(fetch16() + X); wr(ea, asl(rd(ea))); return 7;
        case 0x4A: A = lsr(A); return 2;
        case 0x46: ea = fetch8(); wr(ea, lsr(rd(ea))); return 5;
        case 0x56: ea = (uint8_t)(fetch8() + X); wr(ea, lsr(rd(ea))); return 6;
        case 0x4E: ea = fetch16(); wr(ea, lsr(rd(ea))); return 6;
        case 0x5E: ea = (uint16_t)(fetch16() + X); wr(ea, lsr(rd(ea))); return 7;
        case 0x2A: A = rol(A); return 2;
        case 0x26: ea = fetch8(); wr(ea, rol(rd(ea))); return 5;
        case 0x36: ea = (uint8_t)(fetch8() + X); wr(ea, rol(rd(ea))); return 6;
        case 0x2E: ea = fetch16(); wr(ea, rol(rd(ea))); return 6;
        case 0x3E: ea = (uint16_t)(fetch16() + X); wr(ea, rol(rd(ea))); return 7;
        case 0x6A: A = ror(A); return 2;
        case 0x66: ea = fetch8(); wr(ea, ror(rd(ea))); return 5;
        case 0x76: ea = (uint8_t)(fetch8() + X); wr(ea, ror(rd(ea))); return 6;
        case 0x6E: ea = fetch16(); wr(ea, ror(rd(ea))); return 6;
        case 0x7E: ea = (uint16_t)(fetch16() + X); wr(ea, ror(rd(ea))); return 7;
        /* --- jumps/calls */
        case 0x4C: pc = fetch16(); return 3;
        case 0x6C: ea = fetch16(); { uint16_t lo = rd(ea), hi = rd((uint16_t)((ea & 0xFF00) | ((ea + 1) & 0xFF))); pc = (uint16_t)(lo | (hi << 8)); } return 5;
        case 0x20: { uint16_t t = fetch16(); uint16_t ret = (uint16_t)(pc - 1); push((uint8_t)(ret >> 8)); push((uint8_t)(ret & 0xFF)); pc = t; } return 6;
        case 0x60: { uint8_t lo = pull(); uint8_t hi = pull(); pc = (uint16_t)((lo | (hi << 8)) + 1); } return 6;
        case 0x40: { P = (uint8_t)((pull() & (uint8_t)~0x10) | 0x20); uint8_t lo = pull(); uint8_t hi = pull(); pc = (uint16_t)(lo | (hi << 8)); } return 6;
        case 0x00: push((uint8_t)((pc + 1) >> 8)); push((uint8_t)((pc + 1) & 0xFF)); push((uint8_t)(P | 0x30)); P |= FI; pc = (uint16_t)(rd(0xFFFE) | (rd(0xFFFF) << 8)); return 7;
        /* --- branches */
        case 0x10: branch(!(P & FN)); return 2;
        case 0x30: branch(P & FN); return 2;
        case 0x50: branch(!(P & FV)); return 2;
        case 0x70: branch(P & FV); return 2;
        case 0x90: branch(!(P & FC)); return 2;
        case 0xB0: branch(P & FC); return 2;
        case 0xD0: branch(!(P & FZ)); return 2;
        case 0xF0: branch(P & FZ); return 2;
        /* --- flags */
        case 0x18: P &= (uint8_t)~FC; return 2;
        case 0x38: P |= FC; return 2;
        case 0x58: P &= (uint8_t)~FI; return 2;
        case 0x78: P |= FI; return 2;
        case 0xB8: P &= (uint8_t)~FV; return 2;
        case 0xD8: P &= (uint8_t)~FD; return 2;
        case 0xF8: P |= FD; return 2;
        case 0xEA: return 2;
        default:
            fprintf(stderr, "opcode ilegal %02X em %04X (frame %d)\n", op, pc - 1, frame);
            exit(2);
    }
}

int main(int argc, char **argv)
{
    if (argc < 7) {
        fprintf(stderr, "uso: %s rom.a26 frames fire_frame reset_frame audio.raw events.log [watch]\n", argv[0]);
        return 1;
    }
    FILE *rf = fopen(argv[1], "rb");
    if (!rf) { perror("rom"); return 1; }
    if (fread(rom, 1, 4096, rf) != 4096) { fprintf(stderr, "rom curto\n"); return 1; }
    fclose(rf);
    frames_target = atoi(argv[2]);
    fire_frame = atoi(argv[3]);
    reset_frame = atoi(argv[4]);
    f_audio = fopen(argv[5], "wb");
    f_events = fopen(argv[6], "w");
    watch = argc > 7 ? atoi(argv[7]) : 0;
    int trace_n = argc > 8 ? atoi(argv[8]) : 0;
    for (int i = 0; i < 31; i++) {
        int v = i;
        double f = v == 0 ? 0.0 : floor(0x7fff * v / 30.0 * (30.0 + 30.0) / (30.0 + v));
        mixsum[i] = (int)f;
    }
    /* reset */
    pc = (uint16_t)(rom[0xFFC] | (rom[0xFFD] << 8));
    P = 0x24; SP = 0xFF; A = X = Y = 0;
    ac_reset(&ach[0]);
    ac_reset(&ach[1]);
    frame = 0;
    apply_input(0);

    while (frame < frames_target) {
        if (trace_n > 0) {
            trace_n--;
            if (!(pc >= 0xF002 && pc <= 0xF00F)) fprintf(stderr, "PC=%04X OP=%02X A=%02X X=%02X Y=%02X SP=%02X P=%02X f=%d cyc=%llu ev=%02X\n",
                    pc, rd(pc), A, X, Y, SP, P, frame, (unsigned long long)cycles, ram[0x21]);
        }
        int cyc = step();
        for (int i = 0; i < cyc; i++) { tick_cycle(); riot_tick(); }
    }
    fclose(f_audio);
    fclose(f_events);
    fprintf(stderr, "fim: %d frames, %ld amostras (%.2f s), %llu ciclos\n", frame, sample_count,
            sample_count / 31440.0, (unsigned long long)cycles);
    return 0;
}
