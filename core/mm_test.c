/* Testes do nucleo: gcc -Wall -Wextra -Werror -std=c99 core/mm.c core/mm_test.c */
#include "mm.h"
#include <stdio.h>
#include <string.h>

static int fails = 0, checks = 0;
#define CHECK(c, msg) do { checks++; if (!(c)) { fails++; printf("FAIL %s:%d %s\n", __FILE__, __LINE__, msg); } } while (0)

static void run(MmGame *g, int frames, int16_t tx, uint8_t fire)
{
    for (int i = 0; i < frames; i++) mm_update(g, tx, fire);
}

/* bot simples: mira na coluna do inimigo vivo mais baixo (maior y) */
static int16_t bot_target(const MmGame *g)
{
    int best = -1, bestY = -1;
    for (int i = 0; i < MM_MAX_ENEMIES; i++) {
        const MmEnemy *e = &g->enemies[i];
        if (!e->alive) continue;
        if (e->y > bestY) { bestY = e->y; best = e->x + 4; }
    }
    if (best < 0) return g->playerX;
    if (best < MM_PLAYER_MIN) best = MM_PLAYER_MIN;
    if (best > MM_PLAYER_MAX) best = MM_PLAYER_MAX;
    return (int16_t)best;
}

static void test_init(void)
{
    MmGame g; mm_init(&g);
    CHECK(g.wave == 0, "onda inicial 0");
    CHECK(g.attackWave == 0, "attackWave inicial 0 (hamburguer)");
    CHECK(g.lives == 3, "3 vidas iniciais (INIT_NUM_LIVES)");
    CHECK(g.energy == 83, "energia inicial 83 (MAX_ENERGY_VALUE)");
    CHECK(g.playerX == 80, "nave em PLAYER_START_X=80");
    CHECK(mm_alive_count(&g) == 18, "onda 0 com 18 inimigos");
    CHECK(mm_points(0) == 20 && mm_points(7) == 90 && mm_points(8) == 90, "tabela de pontos 20..90");
    CHECK(mm_sprite_frames(4) == 4 && mm_sprite_frames(0) == 3, "contagem de frames de animacao");
    /* onda 1 (cookies, impar): 12 cookies visiveis (chunks 1 e 2) */
    MmGame c; mm_init(&c); mm_start_wave(&c, 1);
    CHECK(mm_alive_count(&c) == 12, "onda 1 (cookies) tem 12 inimigos visiveis");
    mm_start_wave(&c, 3);
    CHECK(mm_alive_count(&c) == 18, "onda 3 (tires) tem 18 inimigos visiveis");
    mm_start_wave(&c, 5);
    CHECK(mm_alive_count(&c) == 12, "onda 5 (irons) tem 12 inimigos visiveis");
}

static void test_energy_rate(void)
{
    MmGame g; mm_init(&g);
    run(&g, 60, 80, 0);           /* consome o intro */
    uint8_t e0 = g.energy;
    run(&g, 320, 80, 0);          /* 10 tiques de 32 frames */
    CHECK((int)e0 - (int)g.energy == 10, "energia cai 1 a cada 32 frames");
}

static void test_kill_scores(void)
{
    MmGame g; mm_init(&g);
    run(&g, 61, 80, 0);           /* termina intro, onda 0 comeca */
    /* poe a nave sob a coluna 0 e dispara ate matar */
    int startScore = (int)g.score;
    int frames = 0;
    while (g.kills == 0 && frames < 600) {
        int16_t tx = bot_target(&g);
        mm_update(&g, tx, 1);
        frames++;
    }
    CHECK(g.kills >= 1, "bot mata pelo menos 1 inimigo");
    CHECK((int)g.score == startScore + 20, "hamburguer vale 20 pontos");
    CHECK(frames < 600, "morte em tempo razoavel");
}

static void test_wave_clear_and_bonus(void)
{
    MmGame g; mm_init(&g);
    run(&g, 60, 80, 0);
    int guard = 0;
    while (g.wave == 0 && guard < 60 * 240) {
        mm_update(&g, bot_target(&g), 1);
        guard++;
    }
    CHECK(g.wave >= 1, "bot limpa a onda 0 em menos de 240 s");
    CHECK(g.score > 1000, "bonus de energia somado ao placar (>1000)");
    CHECK(mm_alive_count(&g) >= 12, "onda nova com inimigos");

    /* onda 1 deve ter 12 cookies (chunks 1 e 2) */
    MmGame c; mm_init(&c); c.wave = 1; c.attackWave = 1; c.state = MM_WAVE_INTRO; c.stateTimer = 0;
    mm_update(&c, 80, 0);
    CHECK(c.attackWave == 1, "attackWave 1 apos setup");
}

static void test_even_wave_movement(void)
{
    MmGame g; mm_init(&g);
    run(&g, 60, 80, 0);
    int16_t x0 = g.enemies[0].x;
    run(&g, 10, 80, 0);
    CHECK(g.enemies[0].x == x0 + 10, "onda par: formacao anda +1 px/frame");
    /* wrap em 160 */
    MmGame w; mm_init(&w); run(&w, 60, 80, 0);
    w.colX[0] = 158;
    run(&w, 4, 80, 0);
    CHECK(w.colX[0] >= 0 && w.colX[0] < MM_W, "wrap horizontal mantem x em [0,160)");
}

static void test_odd_wave_rotation(void)
{
    MmGame t; mm_init(&t); mm_start_wave(&t, 1);
    /* cookies andam +-1 px por frame e a secao roda quando vertTimer chega a 29 */
    int rot = 0, frames_to_rot = 0;
    int16_t before = t.colX[0];
    for (int i = 0; i < 200 && rot == 0; i++) {
        mm_update(&t, 80, 0);
        if (t.colX[0] != before) { rot = 1; frames_to_rot = i + 1; }
    }
    CHECK(rot == 1 && frames_to_rot <= 90, "onda impar: secao roda (scroll) em ate 90 frames");
    CHECK(t.enemies[3].y < 2 * MM_SECTION_H + 16, "onda impar: inimigos dentro do campo 144 linhas");
    printf("  [cookies] primeira rotacao em %d frames\n", frames_to_rot);
}

static void test_game_over(void)
{
    MmGame g; mm_init(&g);
    int guard = 0;
    while (g.state != MM_GAMEOVER && guard < 60 * 60 * 10) { mm_update(&g, 80, 0); guard++; }
    CHECK(g.state == MM_GAMEOVER, "sem atirar, energia esgota e da game over");
    CHECK(g.lives == 0, "vidas zeradas no game over");
    CHECK(guard > 60 * 100, "leva mais de 100 s (3 x 44 s de energia)");
}

static void test_determinism_and_invariants(void)
{
    MmGame a, b; mm_init(&a); mm_init(&b);
    int bad = 0;
    for (int i = 0; i < 60 * 120; i++) {
        int16_t ta = bot_target(&a);
        mm_update(&a, ta, 1);
        mm_update(&b, ta, 1);
        if (memcmp(&a, &b, sizeof(a)) != 0) { bad = 1; break; }
        if (a.energy > MM_ENERGY_MAX || a.lives > MM_MAX_LIVES) bad = 1;
        if (a.playerX < MM_PLAYER_MIN || a.playerX > MM_PLAYER_MAX) bad = 1;
        for (int k = 0; k < MM_MAX_ENEMIES; k++) {
            if (!a.enemies[k].alive) continue;
            if (a.enemies[k].x < 0 || a.enemies[k].x >= MM_W) bad = 1;
            if (a.enemies[k].y < 0 || a.enemies[k].y >= MM_KERNEL_H) bad = 1;
        }
        if (bad) break;
    }
    CHECK(!bad, "120 s de jogo: estado deterministico e dentro dos limites");
    CHECK(a.score > 0 && a.wave >= 1, "bot pontua e passa de onda em 120 s");
    printf("  [bot 120s] score=%u wave=%u kills=%u shots=%u vidas=%u\n",
           a.score, a.wave, a.kills, a.shots, a.lives);
}

int main(void)
{
    test_init();
    test_energy_rate();
    test_kill_scores();
    test_wave_clear_and_bonus();
    test_even_wave_movement();
    test_odd_wave_rotation();
    test_game_over();
    test_determinism_and_invariants();
    printf("%d/%d checagens ok\n", checks - fails, checks);
    return fails ? 1 : 0;
}
