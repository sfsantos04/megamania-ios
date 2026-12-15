/* Render 3D (ray marching / SDF) dos sprites do Megamania.
 *
 * uso: sdf_sprites <id> <frame> <w> <h> <out.rgba>
 *   id 0..7 = inimigo, 8 = nave.  saida: w*h*4 bytes RGBA (fundo alpha 0).
 * Compila: gcc -O2 -std=c99 -o sdf_sprites tools/sdf_sprites.c -lm
 */
#include <stdio.h>
#include <stdlib.h>
#include <math.h>
#include <string.h>

typedef struct { float x, y, z; } V;
static V v3(float x, float y, float z) { V r = {x, y, z}; return r; }
static V add(V a, V b) { return v3(a.x + b.x, a.y + b.y, a.z + b.z); }
static V sub(V a, V b) { return v3(a.x - b.x, a.y - b.y, a.z - b.z); }
static V mul(V a, float s) { return v3(a.x * s, a.y * s, a.z * s); }
static V vmul(V a, V b) { return v3(a.x * b.x, a.y * b.y, a.z * b.z); }
static float dot(V a, V b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
static float len(V a) { return sqrtf(dot(a, a)); }
static V norm(V a) { float l = len(a); return l > 1e-8f ? mul(a, 1.0f / l) : v3(0, 0, 1); }
static float clampf(float x, float a, float b) { return x < a ? a : (x > b ? b : x); }
static float mixf(float a, float b, float t) { return a + (b - a) * t; }
static float fabsf_(float x) { return x < 0 ? -x : x; }
static float maxf(float a, float b) { return a > b ? a : b; }
static float minf(float a, float b) { return a < b ? a : b; }
static V rotY(V p, float a) { float c = cosf(a), s = sinf(a); return v3(c * p.x + s * p.z, p.y, -s * p.x + c * p.z); }
static V rotZ(V p, float a) { float c = cosf(a), s = sinf(a); return v3(c * p.x - s * p.y, s * p.x + c * p.y, p.z); }
static V rotX(V p, float a) { float c = cosf(a), s = sinf(a); return v3(p.x, c * p.y - s * p.z, s * p.y + c * p.z); }

/* ---------------------------------------------------------------- SDF */
static float sdSphere(V p, float r) { return len(p) - r; }
static float sdEllipsoid(V p, V r)
{
    V q = v3(p.x / r.x, p.y / r.y, p.z / r.z);
    float k0 = len(q);
    if (k0 < 1e-6f) return -minf(r.x, minf(r.y, r.z));
    V q2 = v3(p.x / (r.x * r.x), p.y / (r.y * r.y), p.z / (r.z * r.z));
    float k1 = len(q2);
    return k0 * (k0 - 1.0f) / k1;
}
static float sdRoundBox(V p, V b, float r)
{
    V q = v3(fabsf_(p.x) - b.x, fabsf_(p.y) - b.y, fabsf_(p.z) - b.z);
    V m = v3(maxf(q.x, 0), maxf(q.y, 0), maxf(q.z, 0));
    return len(m) + minf(maxf(q.x, maxf(q.y, q.z)), 0.0f) - r;
}
static float sdCylY(V p, float r, float h) /* cilindro em Y, centrado, com tampa arredondada */
{
    float dx = sqrtf(p.x * p.x + p.z * p.z) - r;
    float dy = fabsf_(p.y) - h;
    float a = maxf(dx, dy);
    float b = sqrtf(maxf(dx, 0) * maxf(dx, 0) + maxf(dy, 0) * maxf(dy, 0));
    return minf(a, 0.0f) + b - 0.02f;
}
static float sdCylZ(V p, float r, float h)
{
    float dx = sqrtf(p.x * p.x + p.y * p.y) - r;
    float dy = fabsf_(p.z) - h;
    float a = maxf(dx, dy);
    float b = sqrtf(maxf(dx, 0) * maxf(dx, 0) + maxf(dy, 0) * maxf(dy, 0));
    return minf(a, 0.0f) + b - 0.02f;
}
static float sdTorusZ(V p, float R, float r) /* anel no plano XY, eixo Z */
{
    float q = sqrtf(p.x * p.x + p.y * p.y) - R;
    return sqrtf(q * q + p.z * p.z) - r;
}
static float sdTorusY(V p, float R, float r) /* anel no plano XZ, eixo Y */
{
    float q = sqrtf(p.x * p.x + p.z * p.z) - R;
    return sqrtf(q * q + p.y * p.y) - r;
}
static float sdCapsule(V p, V a, V b, float r)
{
    V pa = sub(p, a), ba = sub(b, a);
    float h = clampf(dot(pa, ba) / dot(ba, ba), 0, 1);
    return len(sub(pa, mul(ba, h))) - r;
}
static float smin(float a, float b, float k)
{
    float h = clampf(0.5f + 0.5f * (b - a) / k, 0, 1);
    return mixf(b, a, h) - k * h * (1 - h);
}
static float plane(V p, V n, float d) { return dot(p, n) - d; }

/* ------------------------------------------------------------ materiais */
enum { M_BUN = 1, M_PATTY, M_CHEESE, M_LETTUCE, M_SEED, M_COOKIE, M_CHIP, M_BODY,
       M_METAL, M_RUBBER, M_GEM, M_IRON, M_BOW, M_DICE, M_PIP, M_SHIP, M_GLASS, M_ENGINE, M_BRASS };

typedef struct { float r, g, b; float spec, shin, metal, emis; } Mat;
static Mat mats[] = {
    {0, 0, 0, 0, 0, 0, 0},
    /* BUN     */ {0.90f, 0.58f, 0.24f, 0.45f, 26.f, 0.0f, 0.0f},
    /* PATTY   */ {0.24f, 0.12f, 0.07f, 0.25f, 14.f, 0.0f, 0.0f},
    /* CHEESE  */ {0.95f, 0.66f, 0.12f, 0.85f, 48.f, 0.0f, 0.0f},
    /* LETTUCE */ {0.32f, 0.62f, 0.18f, 0.45f, 22.f, 0.0f, 0.0f},
    /* SEED    */ {0.95f, 0.87f, 0.68f, 0.5f, 30.f, 0.0f, 0.0f},
    /* COOKIE  */ {0.78f, 0.52f, 0.24f, 0.35f, 16.f, 0.0f, 0.0f},
    /* CHIP    */ {0.20f, 0.10f, 0.05f, 0.45f, 30.f, 0.0f, 0.0f},
    /* BODY    */ {0.16f, 0.62f, 0.50f, 0.9f, 46.f, 0.35f, 0.0f},
    /* METAL   */ {0.78f, 0.82f, 0.90f, 1.15f, 64.f, 0.85f, 0.0f},
    /* RUBBER  */ {0.09f, 0.10f, 0.13f, 0.30f, 18.f, 0.0f, 0.0f},
    /* GEM     */ {0.55f, 0.78f, 1.00f, 1.4f, 96.f, 0.75f, 0.0f},
    /* IRON    */ {0.62f, 0.74f, 0.92f, 1.05f, 56.f, 0.7f, 0.0f},
    /* BOW     */ {0.72f, 0.74f, 0.92f, 1.0f, 52.f, 0.7f, 0.0f},
    /* DICE    */ {0.92f, 0.90f, 0.82f, 0.45f, 24.f, 0.0f, 0.0f},
    /* PIP     */ {0.10f, 0.09f, 0.08f, 0.6f, 40.f, 0.0f, 0.0f},
    /* SHIP    */ {0.80f, 0.86f, 0.95f, 1.05f, 64.f, 0.75f, 0.0f},
    /* GLASS   */ {0.35f, 0.85f, 1.00f, 1.6f, 110.f, 0.5f, 0.35f},
    /* ENGINE  */ {0.45f, 0.80f, 1.00f, 1.0f, 40.f, 0.0f, 2.2f},
    /* BRASS   */ {0.85f, 0.66f, 0.28f, 0.95f, 48.f, 0.8f, 0.0f},
};
static int g_mat = 0;
static int g_h = 12;   /* altura (linhas TIA) do bloco corrente */
static float dy_of(int base) { return (float)(g_h - base) / 8.0f; }

static void mat_set(int m, float *d) { if (*d < 1e30f) g_mat = m; }

static float uni(float a, float b, int ma, int mb, float *d)
{
    if (b < a) { g_mat = mb; *d = b; } else { g_mat = ma; *d = a; }
    return *d;
}

/* ------------------------------------------------------------- cenas */

static float sc_hamburger(V p0)
{
    V p = v3(p0.x, p0.y - 0.08f, p0.z);   /* sobe o sanduiche 0.08 */
    g_mat = M_BUN;
    /* pao de cima: domo cortado na base (y <= 0.15) */
    V q = sub(p, v3(0, -0.30f, 0));
    float d_top = sdEllipsoid(q, v3(0.84f, 0.62f, 0.84f));
    d_top = maxf(d_top, -(p.y + 0.30f));   /* mantem so a metade de cima (domo) */
    float d = d_top;
    /* sementes de gergelim sobre o domo */
    static const float sx[7] = {-0.50f, -0.14f, 0.28f, 0.60f, -0.34f, 0.10f, 0.44f};
    static const float sz[7] = {0.22f, -0.30f, 0.14f, -0.24f, 0.50f, 0.42f, 0.40f};
    for (int i = 0; i < 7; i++) {
        float r2 = (sx[i] * sx[i] + sz[i] * sz[i]) / (0.84f * 0.84f);
        if (r2 > 0.80f) continue;
        float yy = -0.30f + 0.62f * sqrtf(1.0f - r2) - 0.01f;
        float ds = sdEllipsoid(sub(p, v3(sx[i], yy, sz[i])), v3(0.115f, 0.045f, 0.075f));
        if (ds < d) { d = ds; g_mat = M_SEED; }
    }
    /* alface ondulada */
    float ang = atan2f(p.z, p.x);
    float wob = 0.045f * sinf(ang * 9.0f);
    float d_let = sdTorusY(sub(p, v3(0, -0.33f, 0)), 0.84f + wob, 0.11f);
    if (d_let < d) { d = d_let; g_mat = M_LETTUCE; }
    /* queijo */
    V pq = rotY(p, 0.20f);
    float d_ch = sdRoundBox(sub(pq, v3(0, -0.44f, 0)), v3(0.86f, 0.03f, 0.86f), 0.04f);
    if (d_ch < d) { d = d_ch; g_mat = M_CHEESE; }
    /* carne */
    float d_pat = sdCylY(sub(p, v3(0, -0.56f, 0)), 0.86f, 0.085f);
    d_pat += 0.010f * sinf(p.x * 24.0f) * sinf(p.z * 24.0f);
    if (d_pat < d) { d = d_pat; g_mat = M_PATTY; }
    /* pao de baixo */
    float d_bot = sdRoundBox(sub(p, v3(0, -0.80f, 0)), v3(0.74f, 0.10f, 0.74f), 0.18f);
    if (d_bot < d) { d = d_bot; g_mat = M_BUN; }
    return d;
}

static float sc_cookies(V p, int frame)
{
    float d = 1e30f;
    float ys[2] = {0.25f + dy_of(12), -1.00f + dy_of(12)};
    for (int k = 0; k < 2; k++) {
        V q = v3(p.x, p.y - ys[k], p.z);
        float dd = sdEllipsoid(q, v3(0.95f, 0.46f, 0.95f));
        dd += 0.02f * sinf(q.x * 26.0f) * sinf(q.z * 26.0f);
        if (dd < d) { d = dd; g_mat = M_COOKIE; }
        static const float cx[6] = {-0.42f, 0.18f, 0.48f, -0.18f, 0.02f, 0.55f};
        static const float cz[6] = {0.28f, 0.42f, -0.30f, -0.50f, 0.05f, 0.20f};
        for (int i = 0; i < 6; i++) {
            float ox = (frame == 1) ? 0.10f : 0.0f;
            V c = v3(cx[i] + ox, ys[k] + 0.36f, cz[i]);
            float dc = sdSphere(sub(p, c), 0.15f);
            if (dc < d) { d = dc; g_mat = M_CHIP; }
        }
    }
    return d;
}

static float sc_bugs(V p, int frame)
{
    float d = 1e30f;
    static const float ys[3] = {0.75f, 0.0f, -0.75f};
    for (int k = 0; k < 3; k++) {
        V q = sub(p, v3(0.0f, ys[k], 0));
        float body = sdEllipsoid(q, v3(0.88f, 0.30f, 0.52f));
        float split = fabsf_(q.z) - 0.035f; /* divisao das asas */
        body = maxf(body, -split * -1.0f >= 0 ? body : maxf(body, -split));
        if (body < d) { d = body; g_mat = M_BODY; }
        /* cabeca */
        float head = sdSphere(sub(q, v3(-0.78f, 0.02f, 0)), 0.26f);
        if (head < d) { d = head; g_mat = M_PIP; }
        for (int s = -1; s <= 1; s += 2) {
            float eye = sdSphere(sub(q, v3(-0.95f, 0.10f, 0.14f * s)), 0.085f);
            if (eye < d) { d = eye; g_mat = M_SEED; }
            float l1 = sdCapsule(q, v3(-0.2f, -0.2f, 0.32f * s), v3(-0.45f, -0.52f, 0.62f * s), 0.055f);
            float l2 = sdCapsule(q, v3(0.35f, -0.2f, 0.32f * s), v3(0.55f, -0.52f, 0.62f * s), 0.055f);
            float leg = minf(l1, l2);
            if (leg < d) { d = leg; g_mat = M_PIP; }
            float an = sdCapsule(q, v3(-0.95f, 0.18f, 0.09f * s), v3(-1.12f, 0.54f + (frame == 2 ? 0.1f : 0), 0.24f * s), 0.035f);
            if (an < d) { d = an; g_mat = M_BODY; }
        }
    }
    return d;
}

static float sc_tire(V p, int frame)
{
    V q = sub(p, v3(0, -0.375f + dy_of(13), 0));
    float ang = atan2f(q.y, q.x);
    float tread = 0.035f * sinf(ang * 16.0f);
    float d = sdTorusZ(q, 0.60f, 0.23f + tread);
    g_mat = M_RUBBER;
    float wall = sdTorusZ(q, 0.52f, 0.07f);
    if (wall < d) { d = wall; g_mat = M_RUBBER; }
    float rim = sdCylZ(q, 0.45f, 0.10f);
    if (rim < d) { d = rim; g_mat = M_METAL; }
    for (int i = 0; i < 5; i++) {
        float a = i * (2.0f * 3.14159265f / 5.0f) + (frame == 2 ? 0.31f : 0.0f);
        V r = rotZ(q, a);
        float sp = sdRoundBox(sub(r, v3(0.26f, 0, 0)), v3(0.14f, 0.045f, 0.06f), 0.025f);
        if (sp < d + 0.02f) { sp = maxf(sp, fabsf_(q.z) - 0.115f); }
        if (sp < d) { d = sp; g_mat = M_METAL; }
    }
    float hub = sdCylZ(q, 0.15f, 0.14f);
    if (hub < d) { d = hub; g_mat = M_BRASS; }
    return d;
}

static float sc_diamond(V p, int frame)
{
    float s = (frame == 3) ? 0.60f : 1.0f;
    V q = mul(v3(p.x, p.y - dy_of(9), p.z), 1.0f / s);
    float d = -1e30f;
    /* cintura (8 lados) */
    for (int i = 0; i < 8; i++) {
        float a = i * (3.14159265f / 4.0f) + 0.39f;
        d = maxf(d, plane(q, v3(cosf(a), 0.0f, sinf(a)), 0.70f));
    }
    /* coroa: facetas inclinadas ate a mesa */
    for (int i = 0; i < 8; i++) {
        float a = i * (3.14159265f / 4.0f) + 0.39f;
        d = maxf(d, plane(q, norm(v3(cosf(a) * 0.85f, 0.62f, sinf(a) * 0.85f)), 0.60f));
    }
    d = maxf(d, plane(q, v3(0, 1, 0), 0.34f));
    /* pavilhao: facetas para o fundo */
    for (int i = 0; i < 8; i++) {
        float a = i * (3.14159265f / 4.0f) + 0.39f;
        d = maxf(d, plane(q, norm(v3(cosf(a) * 0.80f, -0.66f, sinf(a) * 0.80f)), 0.60f));
    }
    d = maxf(d, plane(q, v3(0, -1, 0), 0.98f));
    g_mat = M_GEM;
    return d * s;
}

static float sc_iron(V p, int frame)
{
    V q = sub(p, v3(0, -0.375f + dy_of(12), 0));
    g_mat = M_IRON;
    float d = sdRoundBox(sub(q, v3(0, -0.95f, 0)), v3(0.86f, 0.05f, 0.50f), 0.05f); /* solado */
    float body = sdRoundBox(sub(q, v3(0.02f, -0.50f, 0)), v3(0.80f, 0.40f, 0.44f), 0.14f);
    body = maxf(body, plane(q, norm(v3(-0.55f, 0.84f, 0)), -0.42f)); /* frente inclinada */
    body = maxf(body, plane(q, v3(0, -1, 0), 0.62f));
    d = minf(d, body);
    /* cabo em arco */
    V h = sub(q, v3(0.06f, 0.34f, 0));
    float handle = sdTorusZ(sub(v3(h.x, h.y, h.z), v3(0, 0, 0)) , 0.44f, 0.13f);
    handle = maxf(handle, plane(h, v3(0, -1, 0), -0.30f));
    if (handle < d) { d = handle; g_mat = M_PIP; }
    /* postes do cabo */
    for (int s = -1; s <= 1; s += 2) {
        float post = sdCapsule(q, v3(0.06f + s * 0.36f, -0.12f, 0), v3(0.06f + s * 0.36f, 0.30f, 0), 0.08f);
        if (post < d) { d = post; g_mat = M_IRON; }
    }
    if (frame != 1) { /* frente mais clara num frame */
        d += 0.0f;
    }
    return d;
}

static float sc_bowtie(V p, int frame)
{
    V q = p;
    g_mat = M_BOW;
    float d = 1e30f;
    for (int s = -1; s <= 1; s += 2) {
        V r = v3(q.x * s, q.y, q.z);
        /* cunha: caixa arredondada limitada por dois planos */
        float w = sdRoundBox(sub(r, v3(0.55f, 0, 0)), v3(0.44f, 0.62f, 0.30f), 0.08f);
        w = maxf(w, plane(r, norm(v3(-0.80f, 0.60f, 0)), 0.10f));
        w = maxf(w, plane(r, norm(v3(-0.80f, -0.60f, 0)), 0.10f));
        d = minf(d, w);
    }
    float knot = sdRoundBox(q, v3(0.14f, 0.22f, 0.36f), 0.08f);
    if (knot < d) { d = knot; g_mat = M_BRASS; }
    (void)frame;
    return d;
}

static float sc_dice(V p, int frame)
{
    V q = sub(p, v3(0, 0.12f, 0));
    float d = sdRoundBox(q, v3(0.80f, 0.90f, 0.80f), 0.16f);
    g_mat = M_DICE;
    /* pips (concavidades) */
    float pips[6][3];
    int n = 0;
    pips[n][0] = -0.40f; pips[n][1] = 0.46f; pips[n][2] = 0.95f; n++;
    pips[n][0] = 0.40f;  pips[n][1] = 0.46f; pips[n][2] = 0.95f; n++;
    pips[n][0] = -0.40f; pips[n][1] = -0.44f; pips[n][2] = 0.95f; n++;
    pips[n][0] = 0.40f;  pips[n][1] = -0.44f; pips[n][2] = 0.95f; n++;
    if (frame == 1) { pips[n][0] = 0.0f; pips[n][1] = 0.0f; pips[n][2] = 0.95f; n++; }
    if (frame == 2) {
        pips[0][0] = 0.0f; pips[0][1] = 0.0f;
        pips[1][0] = -0.40f; pips[1][1] = 0.46f;
        pips[2][0] = 0.40f; pips[2][1] = 0.46f;
    }
    for (int i = 0; i < n; i++) {
        V c = v3(pips[i][0], pips[i][1], 0.92f);
        V pp = sub(v3(q.x, q.y, q.z), c);
        float dp = sdSphere(pp, 0.19f);
        if (dp < 0.02f) g_mat = M_PIP;
        d = maxf(d, -dp);
    }
    return d;
}

static float sc_ship(V p, int frame)
{
    /* nave vista de cima/3-4, ocupando as 12 linhas de baixo do bloco de 22 */
    V q = sub(p, v3(0, -1.35f, 0));
    g_mat = M_SHIP;
    /* fuselagem afilada (nariz para cima em +y) */
    float fus = sdCapsule(q, v3(0, -1.25f, 0), v3(0, 0.30f, 0), 0.32f);
    fus = smin(fus, sdCapsule(q, v3(0, 0.30f, 0), v3(0, 0.98f, 0), 0.13f), 0.16f);
    fus = smin(fus, sdEllipsoid(sub(q, v3(0, -0.55f, 0)), v3(0.38f, 0.58f, 0.28f)), 0.12f);
    float d = fus;
    /* asas em delta (finas em z) */
    for (int s = -1; s <= 1; s += 2) {
        V r = v3(q.x * s, q.y, q.z);
        V wr = rotZ(r, 0.62f);                                  /* asa enflechada */
        float w = sdRoundBox(sub(wr, v3(0.62f, -0.62f, 0)), v3(0.36f, 0.17f, 0.075f), 0.07f);
        float tip = sdRoundBox(sub(rotZ(r, 1.15f), v3(0.55f, -1.05f, 0)), v3(0.24f, 0.12f, 0.07f), 0.05f);
        w = smin(w, tip, 0.10f);
        d = minf(d, w);
        /* estabilizador vertical na cauda */
        float fin = sdRoundBox(sub(r, v3(0.30f, -1.35f, 0.16f)), v3(0.16f, 0.26f, 0.10f), 0.06f);
        if (fin < d) { d = fin; g_mat = M_METAL; }
        /* canhoes */
        float gun = sdCapsule(r, v3(0.74f, -0.55f, 0), v3(0.74f, 0.62f, 0), 0.058f);
        if (gun < d) { d = gun; g_mat = M_METAL; }
        /* motores + chama */
        float eng = sdCylY(sub(r, v3(0.26f, -1.42f, 0)), 0.20f, 0.22f);
        if (eng < d) { d = eng; g_mat = M_METAL; }
        float flame = sdEllipsoid(sub(r, v3(0.26f, -1.95f - (frame ? 0.10f : 0.0f), 0.02f)),
                                  v3(0.15f, 0.34f, 0.15f));
        if (flame < d) { d = flame; g_mat = M_ENGINE; }
    }
    /* cockpit */
    float gl = sdEllipsoid(sub(q, v3(0, 0.20f, 0.20f)), v3(0.20f, 0.36f, 0.20f));
    if (gl < d) { d = gl; g_mat = M_GLASS; }
    return d;
}

static float scene(int id, int frame, V p)
{
    switch (id) {
        case 0: return sc_hamburger(p);
        case 1: return sc_cookies(p, frame);
        case 2: return sc_bugs(p, frame);
        case 3: return sc_tire(p, frame);
        case 4: return sc_diamond(p, frame);
        case 5: return sc_iron(p, frame);
        case 6: return sc_bowtie(p, frame);
        case 7: return sc_dice(p, frame);
        default: return sc_ship(p, frame);
    }
}

static V normal_at(int id, int frame, V p)
{
    float e = 0.0025f;
    float dx = scene(id, frame, v3(p.x + e, p.y, p.z)) - scene(id, frame, v3(p.x - e, p.y, p.z));
    float dy = scene(id, frame, v3(p.x, p.y + e, p.z)) - scene(id, frame, v3(p.x, p.y - e, p.z));
    float dz = scene(id, frame, v3(p.x, p.y, p.z + e)) - scene(id, frame, v3(p.x, p.y, p.z - e));
    return norm(v3(dx, dy, dz));
}

static float soft_shadow(int id, int frame, V ro, V rd, float mint, float maxt, float k)
{
    float res = 1.0f, t = mint;
    for (int i = 0; i < 42 && t < maxt; i++) {
        float h = scene(id, frame, add(ro, mul(rd, t)));
        if (h < 0.001f) return 0.0f;
        res = minf(res, k * h / t);
        t += clampf(h, 0.02f, 0.35f);
    }
    return clampf(res, 0.0f, 1.0f);
}

static float ambient_occlusion(int id, int frame, V p, V n)
{
    float occ = 0.0f, sca = 1.0f;
    for (int i = 1; i <= 5; i++) {
        float h = 0.02f + 0.09f * i;
        float d = scene(id, frame, add(p, mul(n, h)));
        occ += (h - d) * sca;
        sca *= 0.72f;
    }
    return clampf(1.0f - 1.35f * occ, 0.0f, 1.0f);
}

static V env_color(V rd)
{
    /* ceu sintetico: azul profundo com faixa clara no horizonte */
    float t = clampf(rd.y * 0.5f + 0.5f, 0, 1);
    V c = v3(mixf(0.05f, 0.55f, t * t), mixf(0.07f, 0.72f, t * t), mixf(0.16f, 0.95f, t));
    float band = expf(-fabsf_(rd.y) * 6.0f);
    c = add(c, v3(0.35f * band, 0.30f * band, 0.45f * band));
    return c;
}

static V shade(int id, int frame, V p, V n, V rd, int matId)
{
    Mat m = mats[matId];
    V base = v3(m.r, m.g, m.b);
    V col = v3(0, 0, 0);

    V l1 = norm(v3(0.55f, 0.78f, 0.62f));     /* key light quente */
    V l2 = norm(v3(-0.72f, 0.18f, 0.55f));    /* fill frio */
    V l3 = norm(v3(0.10f, -0.35f, -0.85f));   /* rim das costas */

    float sh = soft_shadow(id, frame, add(p, mul(n, 0.02f)), l1, 0.03f, 3.0f, 9.0f);
    float ao = ambient_occlusion(id, frame, p, n);

    float d1 = maxf(dot(n, l1), 0.0f);
    float d2 = maxf(dot(n, l2), 0.0f);
    float d3 = maxf(dot(n, l3), 0.0f);

    V hv1 = norm(sub(l1, rd));
    float s1 = powf(maxf(dot(n, hv1), 0.0f), m.shin) * m.spec * sh;
    V hv2 = norm(sub(l2, rd));
    float s2 = powf(maxf(dot(n, hv2), 0.0f), m.shin) * m.spec * 0.5f;

    col = add(col, mul(base, d1 * 1.20f * sh * (0.35f + 0.65f * ao)));
    col = add(col, mul(v3(0.55f, 0.70f, 1.00f), 0.22f * d2 * ao));
    col = add(col, mul(v3(0.55f, 0.65f, 1.00f), 0.38f * d3 * (0.3f + 0.7f * ao)));
    col = add(col, mul(v3(1.0f, 0.96f, 0.88f), s1 * 0.95f));
    col = add(col, mul(v3(0.75f, 0.86f, 1.0f), s2 * 0.35f));

    /* ambiente + reflexo para materiais metalicos/vidro */
    V r = norm(sub(rd, mul(n, 2.0f * dot(rd, n))));
    V env = env_color(r);
    float fres = powf(1.0f - maxf(dot(n, mul(rd, -1.0f)), 0.0f), 4.0f);
    col = add(col, mul(env, m.metal * (0.35f + 0.65f * fres) * (0.4f + 0.6f * ao)));
    col = add(col, mul(base, 0.10f * ao * (1.0f - m.metal)));
    col = add(col, mul(base, m.emis * (0.9f + 0.2f * fres)));
    return col;
}

int main(int argc, char **argv)
{
    if (argc < 6) { fprintf(stderr, "uso: %s id frame w h out.rgba\n", argv[0]); return 1; }
    int id = atoi(argv[1]);
    int frame = atoi(argv[2]);
    int W = atoi(argv[3]), H = atoi(argv[4]);
    g_h = (id == 8) ? 22 : (argv[6] ? atoi(argv[6]) : 12);
    const char *outp = argv[5];

    V eye = norm(v3(0.42f, 0.46f, 1.0f));
    float dist = 4.6f;
    V ro = mul(eye, dist);
    V ta = v3(0, 0, 0);
    V ww = norm(sub(ta, ro));
    V uu = norm(v3(ww.z, 0, -ww.x));
    V vv = v3(ww.y * uu.z - ww.z * uu.y, ww.z * uu.x - ww.x * uu.z, ww.x * uu.y - ww.y * uu.x);
    /* enquadramento ortografico suave (quase isometrico, como na arte de referencia) */
    float scale = 0.50f;

    unsigned char *buf = malloc((size_t)W * H * 4);
    if (!buf) return 1;

    for (int y = 0; y < H; y++) {
        for (int x = 0; x < W; x++) {
            float a = ((x + 0.5f) / W - 0.5f) * scale;
            float b = (0.5f - (y + 0.5f) / H) * scale * ((float)H / W);
            V rd = norm(add(add(ww, mul(uu, a)), mul(vv, b)));
            float t = 0.0f;
            int hit = 0;
            g_mat = 0;
            for (int i = 0; i < 140; i++) {
                float d = scene(id, frame, add(ro, mul(rd, t)));
                if (d < 0.0009f) { hit = 1; break; }
                t += d * 0.92f;
                if (t > 9.0f) break;
            }
            int matId = g_mat;
            unsigned char *px = buf + ((size_t)y * W + x) * 4;
            if (!hit) { px[0] = px[1] = px[2] = 0; px[3] = 0; continue; }
            V p = add(ro, mul(rd, t));
            V n = normal_at(id, frame, p);
            int matHit = matId;
            scene(id, frame, add(p, mul(n, 0.004f)));
            if (g_mat) matHit = g_mat;
            V c = shade(id, frame, p, n, rd, matHit);
            /* tonemap simples */
            float r = clampf(c.x, 0, 1), g = clampf(c.y, 0, 1), bl = clampf(c.z, 0, 1);
            r = powf(r, 0.85f); g = powf(g, 0.85f); bl = powf(bl, 0.85f);
            px[0] = (unsigned char)(r * 255.0f);
            px[1] = (unsigned char)(g * 255.0f);
            px[2] = (unsigned char)(bl * 255.0f);
            px[3] = 255;
        }
    }
    FILE *f = fopen(outp, "wb");
    if (!f) { free(buf); return 1; }
    fwrite(buf, 1, (size_t)W * H * 4, f);
    fclose(f);
    free(buf);
    return 0;
}
