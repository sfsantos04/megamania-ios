#include "mm.h"
#include <string.h>

static const uint8_t SPRITE_FRAMES_T[8] = {3, 3, 3, 3, 4, 3, 4, 3};
/* linhas do frame 0 (base) de cada inimigo, do ROM */
static const uint8_t SPRITE_ROWS[8] = {9, 12, 9, 13, 9, 12, 9, 11};
/* pontos por inimigo (PointValueTable, BCD $20..$90 -> decimal) */
static const uint16_t POINTS[9] = {20, 30, 40, 50, 60, 70, 80, 90, 90};
/* chunks visiveis por secao nas ondas impares (0xFF = nao existe) */
static const uint8_t ODD_CHUNKS[8][3] = {
    {0, 1, 2}, {1, 2, 0xFF}, {0, 1, 2}, {1, 2, 3},
    {0, 1, 2}, {1, 2, 0xFF}, {0, 1, 2}, {0, 1, 2}
};

uint8_t mm_sprite_frames(uint8_t id) { return SPRITE_FRAMES_T[id & 7]; }
uint8_t mm_sprite_rows(uint8_t id, uint8_t frame) { (void)frame; return SPRITE_ROWS[id & 7]; }
uint16_t mm_points(uint8_t attackWave) { return POINTS[attackWave < 8 ? attackWave : 8]; }

static uint16_t bcd_to_dec(uint16_t bcd)
{
    uint16_t r = 0, mul = 1;
    while (bcd) { r += (uint16_t)(mul * (bcd & 0x0F)); mul *= 10; bcd >>= 4; }
    return r;
}

/* pontos em BCD como no ROM */
static const uint16_t POINTS_BCD[9] = {0x20, 0x30, 0x40, 0x50, 0x60, 0x70, 0x80, 0x90, 0x90};

uint8_t mm_alive_count(const MmGame *g)
{
    uint8_t n = 0;
    for (int i = 0; i < MM_MAX_ENEMIES; i++) n += g->enemies[i].alive ? 1 : 0;
    return n;
}

static int odd_wave(const MmGame *g) { return (g->wave & 1) != 0; }

/* xorshift8: substituto deterministico do NextRandom do ROM (o algoritmo
 * exato do LFSR do ROM nao foi extraido; ver README, secao Fidelidade) */
static uint8_t next_rng(MmGame *g)
{
    uint8_t x = g->rng;
    x ^= (uint8_t)(x << 3);
    x ^= (uint8_t)(x >> 5);
    x ^= (uint8_t)(x << 1);
    if (x == 0) x = 0x5D;
    g->rng = x;
    return x;
}

static int wrap_x(int x)
{
    while (x >= MM_W) x -= MM_W;
    while (x < 0) x += MM_W;
    return x;
}

static void place_enemy(MmEnemy *e, uint8_t id, uint8_t col, uint8_t row, int x, int y, uint8_t h)
{
    e->alive = 1;
    e->id = id;
    e->col = col;
    e->row = row;
    e->x = (int16_t)x;
    e->y = (int16_t)y;
    e->w = 8;
    e->h = h;
}

static void spawn_wave(MmGame *g)
{
    g->attackWave = (uint8_t)(g->wave & 7);
    g->cycle = (uint8_t)(g->wave >> 3);
    g->waveFrame = 0;
    g->vertTimer = 0;
    g->animFrame = 0;
    g->missileOn = 0;
    g->emOn[0] = g->emOn[1] = 0;
    g->emTimer = 70;
    g->energy = MM_ENERGY_MAX;
    g->movePattern = 0xAA; /* (INIT_ENEMY_HORIZ_MOVE << 4) | INIT_ENEMY_HORIZ_MOVE */
    g->state = MM_WAVE_INTRO;
    g->stateTimer = 45;
    memset(g->enemies, 0, sizeof(g->enemies));

    int odd = odd_wave(g);
    for (int c = 0; c < MM_COLS; c++) {
        if (odd) g->colX[c] = (int16_t)(14 + c * 26);
        else     g->colX[c] = (int16_t)(c * 27);
    }
    int k = 0;
    for (int c = 0; c < MM_COLS; c++) {
        for (int r = 0; r < MM_ROWS; r++) {
            MmEnemy *e = &g->enemies[k++];
            if (odd) {
                uint8_t chunk = ODD_CHUNKS[g->attackWave][r];
                if (chunk == 0xFF) { e->alive = 0; continue; }
                place_enemy(e, g->attackWave, (uint8_t)c, (uint8_t)r,
                            g->colX[c], MM_SECTION_H * c + MM_ROW_PITCH * chunk, 4);
            } else {
                place_enemy(e, g->attackWave, (uint8_t)c, (uint8_t)r,
                            g->colX[c], 4 + r * 18 + (c & 1) * 9, 9);
            }
        }
    }
}

void mm_init(MmGame *g)
{
    memset(g, 0, sizeof(*g));
    g->lives = MM_INIT_LIVES;
    g->playerX = MM_PLAYER_START;
    g->energy = MM_ENERGY_MAX;
    g->wave = 0;
    g->rng = 0x5D;
    g->nextExtraLife = 10000;
    spawn_wave(g);
    g->stateTimer = 60;
}

void mm_start_wave(MmGame *g, uint16_t wave)
{
    g->wave = wave;
    spawn_wave(g);
    g->state = MM_PLAYING;
    g->stateTimer = 0;
}

static void sync_odd_positions(MmGame *g)
{
    for (int i = 0; i < MM_MAX_ENEMIES; i++) {
        MmEnemy *e = &g->enemies[i];
        if (!e->alive) continue;
        e->x = g->colX[e->col];
    }
}

/* rotaciona as secoes para baixo: o conteudo da secao s vai para s+1 e a
 * secao 5 reaparece no topo com X novo (exceto na onda dos ferros) */
static void scroll_sections_down(MmGame *g)
{
    int16_t bottom = g->colX[MM_COLS - 1];
    for (int c = MM_COLS - 1; c > 0; c--) g->colX[c] = g->colX[c - 1];
    if (g->attackWave == 5) { /* ID_IRON: mantem o X dentro de 26..64 */
        g->colX[0] = bottom;
    } else {
        g->colX[0] = (int16_t)(16 + (next_rng(g) & 0x7F));
    }
    for (int i = 0; i < MM_MAX_ENEMIES; i++) {
        MmEnemy *e = &g->enemies[i];
        if (!e->alive) continue;
        e->col = (uint8_t)((e->col + 1) % MM_COLS);
        e->y = (int16_t)(MM_SECTION_H * e->col + MM_ROW_PITCH * (odd_wave(g)
                 ? ODD_CHUNKS[g->attackWave][e->row] : e->row));
        e->x = g->colX[e->col];
    }
}

static void rotate_move_pattern(MmGame *g)
{
    /* ror enemyHorizMovementPattern */
    uint8_t p = g->movePattern;
    g->movePattern = (uint8_t)((p >> 1) | ((p & 1) << 7));
}

static void move_formation_horizontally(MmGame *g)
{
    uint8_t pat = g->movePattern;
    for (int c = MM_COLS - 1; c >= 0; c--) {
        int x = g->colX[c] + 1;
        uint8_t carry = (uint8_t)(pat & 0x80);
        pat = (uint8_t)(pat << 1);
        if (carry) x -= 2;
        g->colX[c] = (int16_t)wrap_x(x);
    }
    sync_odd_positions(g);
}

static void add_score(MmGame *g, uint16_t pts)
{
    g->score += pts;
    while (g->score >= g->nextExtraLife && g->lives < MM_MAX_LIVES) {
        g->lives++;
        g->nextExtraLife += 10000;
    }
}

static void player_hit(MmGame *g)
{
    if (g->state != MM_PLAYING) return;
    g->state = MM_DYING;
    g->deathTimer = MM_DEATH_FRAMES;
    g->energy = 0;
    g->missileOn = 0;
    g->emOn[0] = g->emOn[1] = 0;
    g->lastEvent |= MM_EV_PLAYER_HIT;
}

static int rects_overlap(int ax, int ay, int aw, int ah, int bx, int by, int bw, int bh)
{
    return ax < bx + bw && bx < ax + aw && ay < by + bh && by < ay + ah;
}

static void update_enemy_missiles(MmGame *g)
{
    int speed = MM_ENEMY_MISSILE_SPEED + (g->wave >= MM_MEGA_CYCLE * 2 ? 1 : 0);
    for (int i = 0; i < 2; i++) {
        if (!g->emOn[i]) continue;
        g->emY[i] = (int16_t)(g->emY[i] + speed);
        if (g->emY[i] >= MM_PLAYER_Y + MM_PLAYER_H) { g->emOn[i] = 0; continue; }
        if (g->state == MM_PLAYING &&
            rects_overlap(g->emX[i], g->emY[i], 2, 6,
                          g->playerX, MM_PLAYER_Y, MM_PLAYER_W, MM_PLAYER_H)) {
            g->emOn[i] = 0;
            player_hit(g);
        }
    }
}

static void fire_enemy_missile(MmGame *g)
{
    int slot = g->emOn[0] ? (g->emOn[1] ? -1 : 1) : 0;
    if (slot < 0) return;
    int alive = mm_alive_count(g);
    if (alive == 0) return;
    int pick = next_rng(g) % alive;
    for (int i = 0; i < MM_MAX_ENEMIES; i++) {
        MmEnemy *e = &g->enemies[i];
        if (!e->alive) continue;
        if (pick-- == 0) {
            g->emOn[slot] = 1;
            g->emX[slot] = (int16_t)(e->x + 3);
            g->emY[slot] = (int16_t)(e->y + e->h);
            g->lastEvent |= MM_EV_ENEMY_FIRE;
            return;
        }
    }
}

static int player_touching_enemy(const MmGame *g)
{
    for (int i = 0; i < MM_MAX_ENEMIES; i++) {
        const MmEnemy *e = &g->enemies[i];
        if (!e->alive) continue;
        if (rects_overlap(e->x, e->y, e->w, e->h,
                          g->playerX, MM_PLAYER_Y, MM_PLAYER_W, MM_PLAYER_H)) return 1;
    }
    return 0;
}

void mm_update(MmGame *g, int16_t targetX, uint8_t firing)
{
    g->lastEvent = MM_EV_NONE;
    g->frame++;

    if (g->state == MM_WAVE_INTRO) {
        if (--g->stateTimer == 0) g->state = MM_PLAYING;
        return;
    }

    if (g->state == MM_GAMEOVER) return;

    if (g->state == MM_DYING) {
        if ((g->frame & 3) == 0) {
            if (--g->deathTimer == 0) {
                if (g->lives > 0) g->lives--;
                if (g->lives == 0) {
                    g->state = MM_GAMEOVER;
                } else {
                    g->playerX = MM_PLAYER_START;
                    spawn_wave(g);
                    g->stateTimer = 30;
                    g->lastEvent |= MM_EV_RESPAWN;
                }
            }
        }
        return;
    }

    g->waveFrame++;

    /* animacao: 1 passo a cada 4 frames (frameCount & 3) */
    if ((g->frame & 3) == 0) {
        uint8_t nf = SPRITE_FRAMES_T[g->attackWave];
        g->animFrame = (uint8_t)((g->animFrame + 1) % nf);
    }

    /* jogador: posicao direta do alvo, limitada por PLAYER_XMIN/XMAX */
    if (targetX < MM_PLAYER_MIN) targetX = MM_PLAYER_MIN;
    if (targetX > MM_PLAYER_MAX) targetX = MM_PLAYER_MAX;
    g->playerX = targetX;

    /* disparo: um missil por vez (como no ROM) */
    if (firing && !g->missileOn) {
        g->missileOn = 1;
        g->missileX = g->playerX;
        g->missileY = MM_PLAYER_Y - 8;
        g->shots++;
        g->lastEvent |= MM_EV_FIRE;
    }
    if (g->missileOn) {
        g->missileY = (int16_t)(g->missileY - MM_MISSILE_SPEED);
        g->missileX = g->playerX; /* missil guiado (game 1) */
        if (g->missileY < 0) g->missileOn = 0;
    }

    int odd = odd_wave(g);
    if (!odd) {
        /* ondas pares: formacao atravessa a tela */
        int move = 1;
        if (g->wave >= MM_MEGA_CYCLE - 1) {
            uint8_t fc = (uint8_t)(g->frame & 0xFF);
            if (fc >= 80 && fc < 128) move = 0;
            else if (fc >= 128) move = 2;
        }
        if (move) {
            for (int c = 0; c < MM_COLS; c++) g->colX[c] = (int16_t)wrap_x(g->colX[c] + move);
            for (int i = 0; i < MM_MAX_ENEMIES; i++) {
                MmEnemy *e = &g->enemies[i];
                if (e->alive) e->x = g->colX[e->col];
            }
        }
    } else {
        /* ondas impares: formacao desce por secoes */
        if (g->wave >= MM_MEGA_CYCLE - 1 || ((g->frame & 0x50) == 0)) {
            g->vertTimer++;
            if (g->vertTimer >= 29) {
                g->vertTimer = 0;
                scroll_sections_down(g);
                rotate_move_pattern(g);
            }
        }
        uint8_t id = g->attackWave;
        if (id == 1) {                 /* cookies: +-1 px alternando com bit 7 */
            int dir = (g->frame & 0x80) ? 1 : -1;
            for (int c = 0; c < MM_COLS; c++) g->colX[c] = (int16_t)wrap_x(g->colX[c] + dir);
            sync_odd_positions(g);
        } else if (id == 3) {          /* tires: padrao de 4 bits por frame */
            move_formation_horizontally(g);
        } else if (id == 5) {          /* irons: passeio aleatorio em 26..64 */
            if ((g->frame & 1) == 0) {
                int dir = (next_rng(g) & 0x80) ? -1 : 1;
                for (int c = 0; c < MM_COLS; c++) {
                    int x = g->colX[c] + dir;
                    if (x < 26) x = 26;
                    if (x > 64) x = 64;
                    g->colX[c] = (int16_t)x;
                }
                sync_odd_positions(g);
            }
        } else if (id == 7 && g->wave >= MM_MEGA_CYCLE) {
            move_formation_horizontally(g);
        }
    }

    /* missil do jogador x inimigos */
    if (g->missileOn) {
        for (int i = 0; i < MM_MAX_ENEMIES; i++) {
            MmEnemy *e = &g->enemies[i];
            if (!e->alive) continue;
            if (rects_overlap(g->missileX, g->missileY, 2, 6, e->x, e->y, e->w, e->h)) {
                e->alive = 0;
                g->missileOn = 0;
                g->kills++;
                g->lastKillId = e->id;
                g->lastKillX = (int16_t)(e->x + 4);
                g->lastKillY = (int16_t)(e->y + e->h / 2);
                g->lastEvent |= MM_EV_KILL;
                add_score(g, bcd_to_dec(POINTS_BCD[g->attackWave]));
                break;
            }
        }
    }

    /* energia: -1 a cada 32 frames; zero = perde a nave */
    if ((g->frame & (MM_ENERGY_TICK - 1)) == 0 && g->energy > 0) {
        g->energy--;
        if (g->energy == 0) player_hit(g);
    }

    /* inimigos atiram */
    if (g->state == MM_PLAYING) {
        if (g->emTimer > 0) g->emTimer--;
        if (g->emTimer == 0) {
            int base = 120 - 10 * g->attackWave - 25 * g->cycle;
            if (base < 22) base = 22;
            g->emTimer = (uint8_t)(base + (next_rng(g) % 24));
            fire_enemy_missile(g);
        }
    }

    update_enemy_missiles(g);

    if (g->state == MM_PLAYING && player_touching_enemy(g)) player_hit(g);

    /* onda limpa: bonus pela energia restante e proxima onda */
    if (g->state == MM_PLAYING && mm_alive_count(g) == 0) {
        uint16_t prev = POINTS_BCD[g->attackWave == 0 ? 8 : g->attackWave - 1];
        while (g->energy > 0) {
            add_score(g, bcd_to_dec(prev));
            g->energy--;
        }
        g->lastEvent |= MM_EV_WAVE_CLEAR;
        g->wave++;
        spawn_wave(g);
    }
}
