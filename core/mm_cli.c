/* CLI: roda o nucleo com um bot e imprime um frame em JSON (para o preview em PIL).
 * uso: ./mm_cli <frames> [wave]
 */
#include "mm.h"
#include <stdio.h>
#include <stdlib.h>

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

int main(int argc, char **argv)
{
    int frames = argc > 1 ? atoi(argv[1]) : 240;
    int wave = argc > 2 ? atoi(argv[2]) : 0;
    MmGame g;
    mm_init(&g);
    if (wave > 0) mm_start_wave(&g, (uint16_t)wave);
    for (int i = 0; i < frames; i++) mm_update(&g, bot_target(&g), 1);

    printf("{\n");
    printf(" \"score\": %u, \"wave\": %u, \"attackWave\": %u, \"energy\": %u, \"lives\": %u,\n",
           g.score, g.wave, g.attackWave, g.energy, g.lives);
    printf(" \"state\": %u, \"animFrame\": %u, \"frame\": %u, \"kills\": %u,\n",
           g.state, g.animFrame, g.frame, g.kills);
    printf(" \"playerX\": %d,\n", g.playerX);
    if (g.missileOn) printf(" \"missile\": [%d, %d],\n", g.missileX, g.missileY);
    else printf(" \"missile\": null,\n");
    printf(" \"em\": [");
    int first = 1;
    for (int i = 0; i < 2; i++) {
        if (!g.emOn[i]) continue;
        if (!first) printf(", ");
        printf("[%d, %d]", g.emX[i], g.emY[i]);
        first = 0;
    }
    printf("],\n \"enemies\": [");
    first = 1;
    for (int i = 0; i < MM_MAX_ENEMIES; i++) {
        const MmEnemy *e = &g.enemies[i];
        if (!e->alive) continue;
        if (!first) printf(", ");
        printf("{\"id\": %u, \"x\": %d, \"y\": %d, \"h\": %u, \"row\": %u, \"col\": %u}",
               e->id, e->x, e->y, e->h, e->row, e->col);
        first = 0;
    }
    printf("]\n}\n");
    return 0;
}
