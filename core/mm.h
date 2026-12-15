/* Megamania — núcleo de regras portado do disassembly do Atari 2600 (NTSC, 60 Hz).
 *
 * Unidades: espaço nativo do TIA, 160 x 192 pixels, Y crescendo para baixo.
 * Regras e constantes vêm do disassembly de Dennis Debro
 * (milnak/atari-vcs-disassembly, "Megamania (1982) (Activision)").
 */
#ifndef MM_CORE_H
#define MM_CORE_H

#include <stdint.h>

#define MM_W 160
#define MM_H 192
#define MM_KERNEL_H 144          /* H_KERNEL */
#define MM_COLS 6                /* MAX_ENEMY_SECTIONS */
#define MM_ROWS 3
#define MM_MAX_ENEMIES (MM_COLS * MM_ROWS)
#define MM_ENERGY_MAX 83         /* MAX_ENERGY_VALUE */
#define MM_ENERGY_TICK 32        /* dec 1 a cada 32 frames (frameCount & $1F) */
#define MM_PLAYER_Y 144
#define MM_PLAYER_W 8
#define MM_PLAYER_H 12
#define MM_PLAYER_MIN 24         /* PLAYER_XMIN */
#define MM_PLAYER_MAX 132        /* PLAYER_XMAX */
#define MM_PLAYER_START 80       /* PLAYER_START_X */
#define MM_MISSILE_SPEED 4
#define MM_ENEMY_MISSILE_SPEED 2
#define MM_DEATH_FRAMES 32       /* MAX_DEATH_TIME */
#define MM_INIT_LIVES 3          /* INIT_NUM_LIVES */
#define MM_MAX_LIVES 6           /* MAX_NUM_LIVES */
#define MM_MEGA_CYCLE 8
#define MM_SECTION_H 24
#define MM_ROW_PITCH 4

enum { MM_PLAYING = 0, MM_DYING = 1, MM_GAMEOVER = 2, MM_WAVE_INTRO = 3 };

enum {
    MM_EV_NONE = 0,
    MM_EV_KILL = 1,
    MM_EV_PLAYER_HIT = 2,
    MM_EV_WAVE_CLEAR = 4,
    MM_EV_FIRE = 8,
    MM_EV_ENEMY_FIRE = 16,
    MM_EV_RESPAWN = 32
};

typedef struct {
    uint8_t alive;
    uint8_t id;                  /* 0..7 = attackWave */
    uint8_t col, row;
    uint8_t w, h;                /* caixa de colisao (px TIA) */
    int16_t x, y;                /* canto superior esquerdo */
} MmEnemy;

typedef struct {
    uint8_t state;
    uint32_t score;
    uint8_t energy;
    uint8_t lives;
    uint16_t wave;               /* 0-based */
    uint8_t attackWave;          /* wave & 7 */
    uint8_t cycle;               /* wave >> 3 */
    uint16_t frame;              /* frameCount global */
    uint16_t waveFrame;
    int16_t playerX;
    uint8_t deathTimer;
    uint8_t stateTimer;
    uint8_t missileOn;
    int16_t missileX, missileY;
    uint8_t emOn[2];
    int16_t emX[2], emY[2];
    uint8_t emTimer;
    uint8_t rng;
    uint8_t vertTimer;           /* oddAttackWaveVertPos */
    uint8_t movePattern;         /* enemyHorizMovementPattern */
    int16_t colX[MM_COLS];
    uint8_t pattern[MM_COLS];
    uint8_t animFrame;
    uint32_t nextExtraLife;
    uint32_t kills, shots;
    uint8_t lastEvent;
    uint8_t lastKillId;
    int16_t lastKillX, lastKillY;
    MmEnemy enemies[MM_MAX_ENEMIES];
} MmGame;

void mm_init(MmGame *g);
void mm_start_wave(MmGame *g, uint16_t wave); /* usado pelos testes e pelo replay */
void mm_update(MmGame *g, int16_t targetX, uint8_t firing);
uint8_t mm_sprite_frames(uint8_t id);
uint8_t mm_sprite_rows(uint8_t id, uint8_t frame);
uint16_t mm_points(uint8_t attackWave);
uint8_t mm_alive_count(const MmGame *g);

#endif /* MM_CORE_H */
