/* sw_core.h - shared types and the mesh "brush" used to craft every asset in Swell (from Hedgerow). */
#pragma once
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <stdint.h>
#include "mgs_math.h"
#include "sw_layers.h"

#define PI 3.14159265f
#define TAU 6.2831853f

/* one vertex for everything lit: world-space position & normal, uv, tint, material */
typedef struct { float p[3], n[3], uv[2]; uint8_t c[4]; uint8_t m[4]; } V;   /* m: layer, material, wind, emissive */
enum { M_OPAQUE = 0, M_FOLIAGE = 1, M_EMISSIVE = 2, M_GLASS = 3, M_GLOSS = 4, M_EYE = 5, M_IRID = 6, M_FUR = 7, M_GROUNDCARD = 8 };

typedef struct { V *v; int n, cap; uint8_t *d; } mesh;
static uint8_t g_detail;   /* set while crafting geometry that far LODs may drop */
static void mpush(mesh *m, const V *v) {
    if (m->n == m->cap) { m->cap = m->cap ? m->cap * 2 : 4096; m->v = realloc(m->v, sizeof(V) * m->cap); m->d = realloc(m->d, m->cap); }
    m->d[m->n] = g_detail; m->v[m->n++] = *v;
}

/* ---- tiny rng ---- */
static uint32_t RS = 0x1234567u;
static inline uint32_t rnd(void) { RS ^= RS << 13; RS ^= RS >> 17; RS ^= RS << 5; return RS; }
static inline float frand(void) { return (rnd() >> 8) * (1.0f / 16777216.0f); }
static inline float frr(float a, float b) { return a + (b - a) * frand(); }
static inline float hash2f(int x, int y) { uint32_t h = (uint32_t)x * 374761393u + (uint32_t)y * 668265263u; h = (h ^ (h >> 13)) * 1274126177u; return ((h ^ (h >> 16)) & 0xFFFFFF) / 16777216.0f; }
static float vnoise(float x, float y) {
    int ix = (int)floorf(x), iy = (int)floorf(y); float fx = x - ix, fy = y - iy;
    fx = fx * fx * (3 - 2 * fx); fy = fy * fy * (3 - 2 * fy);
    float a = hash2f(ix, iy), b = hash2f(ix + 1, iy), c = hash2f(ix, iy + 1), d = hash2f(ix + 1, iy + 1);
    return a + (b - a) * fx + (c - a) * fy + (a - b - c + d) * fx * fy;
}
static float fbm2(float x, float y) { return vnoise(x, y) * 0.5f + vnoise(x * 2.1f + 7, y * 2.1f + 3) * 0.3f + vnoise(x * 4.3f + 1, y * 4.3f + 9) * 0.2f; }

static inline vec3 v3n(float x, float y, float z) { return v3_norm(v3(x, y, z)); }
static inline vec3 rgb(int r, int g, int b) { return v3(r / 255.f, g / 255.f, b / 255.f); }

/* ---- the brush: current tint / layer / material / wind + a placement transform ---- */
static struct {
    mesh *m;
    vec3 col; int layer, mat; float wind, emis;
    vec3 o; float c, s, sc;          /* transform: scale, yaw about y, then translate */
    float uvs;                       /* metres per texture tile for box faces */
} BR = { 0, { 1, 1, 1 }, 0, 0, 0, 0, { 0, 0, 0 }, 1, 0, 1, 1 };

static void br_place(float x, float y, float z, float yaw, float sc) { BR.o = v3(x, y, z); BR.c = cosf(yaw); BR.s = sinf(yaw); BR.sc = sc; }
static void br_reset(void) { br_place(0, 0, 0, 0, 1); }
static void br_paint(vec3 col, int layer, int mat) { BR.col = col; BR.layer = layer; BR.mat = mat; BR.wind = 0; BR.emis = 0; }
static inline vec3 xp(vec3 p) { return v3(BR.o.x + (p.x * BR.c + p.z * BR.s) * BR.sc, BR.o.y + p.y * BR.sc, BR.o.z + (-p.x * BR.s + p.z * BR.c) * BR.sc); }
static inline vec3 xn(vec3 n) { return v3(n.x * BR.c + n.z * BR.s, n.y, -n.x * BR.s + n.z * BR.c); }

static inline uint8_t u8c(float f) { f = f < 0 ? 0 : f > 1 ? 1 : f; return (uint8_t)(f * 255 + 0.5f); }
static void vert(vec3 p, vec3 n, float u, float v, vec3 col) {
    V o; vec3 P = xp(p), N = v3_norm(xn(n));
    o.p[0] = P.x; o.p[1] = P.y; o.p[2] = P.z; o.n[0] = N.x; o.n[1] = N.y; o.n[2] = N.z; o.uv[0] = u; o.uv[1] = v;
    o.c[0] = u8c(col.x); o.c[1] = u8c(col.y); o.c[2] = u8c(col.z); o.c[3] = 255;
    o.m[0] = (uint8_t)BR.layer; o.m[1] = (uint8_t)BR.mat; o.m[2] = u8c(BR.wind); o.m[3] = u8c(BR.emis);
    mpush(BR.m, &o);
}
static void tri_n(vec3 a, vec3 b, vec3 c, vec3 na, vec3 nb, vec3 nc, float ua, float va, float ub, float vb, float uc, float vc) {
    vert(a, na, ua, va, BR.col); vert(b, nb, ub, vb, BR.col); vert(c, nc, uc, vc, BR.col);
}
static void quad_uv(vec3 a, vec3 b, vec3 c, vec3 d, float u0, float v0, float u1, float v1) {   /* a b c d counter-clockwise seen from the front */
    vec3 n = v3_norm(v3_cross(v3_sub(b, a), v3_sub(d, a)));
    tri_n(a, b, c, n, n, n, u0, v1, u1, v1, u1, v0);
    tri_n(a, c, d, n, n, n, u0, v1, u1, v0, u0, v0);
}
/* axis-aligned box in local space with world-ish uv (BR.uvs metres per tile). faces: bit mask of faces to skip (1=-x 2=+x 4=-y 8=+y 16=-z 32=+z) */
static void box_skip(vec3 a, vec3 b, int skip) {
    float s = 1.0f / BR.uvs;
    if (!(skip & 32)) quad_uv(v3(a.x, a.y, b.z), v3(b.x, a.y, b.z), v3(b.x, b.y, b.z), v3(a.x, b.y, b.z), a.x * s, -b.y * s, b.x * s, -a.y * s);
    if (!(skip & 16)) quad_uv(v3(b.x, a.y, a.z), v3(a.x, a.y, a.z), v3(a.x, b.y, a.z), v3(b.x, b.y, a.z), -b.x * s, -b.y * s, -a.x * s, -a.y * s);
    if (!(skip & 2)) quad_uv(v3(b.x, a.y, b.z), v3(b.x, a.y, a.z), v3(b.x, b.y, a.z), v3(b.x, b.y, b.z), -b.z * s, -b.y * s, -a.z * s, -a.y * s);
    if (!(skip & 1)) quad_uv(v3(a.x, a.y, a.z), v3(a.x, a.y, b.z), v3(a.x, b.y, b.z), v3(a.x, b.y, a.z), a.z * s, -b.y * s, b.z * s, -a.y * s);
    if (!(skip & 8)) quad_uv(v3(a.x, b.y, b.z), v3(b.x, b.y, b.z), v3(b.x, b.y, a.z), v3(a.x, b.y, a.z), a.x * s, a.z * s, b.x * s, b.z * s);
    if (!(skip & 4)) quad_uv(v3(a.x, a.y, a.z), v3(b.x, a.y, a.z), v3(b.x, a.y, b.z), v3(a.x, a.y, b.z), a.x * s, a.z * s, b.x * s, b.z * s);
}
static void box(vec3 a, vec3 b) { box_skip(a, b, 0); }

static void frame_of(vec3 d, vec3 *u, vec3 *v) {
    vec3 t = fabsf(d.y) < 0.95f ? v3(0, 1, 0) : v3(1, 0, 0);
    *u = v3_norm(v3_cross(d, t)); *v = v3_cross(*u, d);
}
/* tapered tube from a to b; v runs along length (vscale per metre), u around */
static void tube(vec3 a, vec3 b, float ra, float rb, int sides, float vscale) {
    vec3 d = v3_sub(b, a); float L = v3_len(d); d = v3_scale(d, 1.0f / (L + 1e-9f));
    vec3 u, w; frame_of(d, &u, &w);
    for (int i = 0; i < sides; i++) {
        float a0 = TAU * i / sides, a1 = TAU * (i + 1) / sides;
        vec3 n0 = v3_add(v3_scale(u, cosf(a0)), v3_scale(w, sinf(a0))), n1 = v3_add(v3_scale(u, cosf(a1)), v3_scale(w, sinf(a1)));
        vec3 p00 = v3_add(a, v3_scale(n0, ra)), p01 = v3_add(a, v3_scale(n1, ra)), p10 = v3_add(b, v3_scale(n0, rb)), p11 = v3_add(b, v3_scale(n1, rb));
        float u0 = (float)i / sides, u1 = (float)(i + 1) / sides;
        tri_n(p00, p01, p11, n0, n1, n1, u0, 0, u1, 0, u1, L * vscale);
        tri_n(p00, p11, p10, n0, n1, n0, u0, 0, u1, L * vscale, u0, L * vscale);
    }
}
static void disc(vec3 c, vec3 n, float r, int sides) {
    vec3 u, w; frame_of(n, &u, &w);
    for (int i = 0; i < sides; i++) {
        float a0 = TAU * i / sides, a1 = TAU * (i + 1) / sides;
        vec3 p0 = v3_add(c, v3_add(v3_scale(u, cosf(a0) * r), v3_scale(w, sinf(a0) * r)));
        vec3 p1 = v3_add(c, v3_add(v3_scale(u, cosf(a1) * r), v3_scale(w, sinf(a1) * r)));
        tri_n(c, p1, p0, n, n, n, 0.5f, 0.5f, 0.5f + cosf(a1) * 0.5f, 0.5f + sinf(a1) * 0.5f, 0.5f + cosf(a0) * 0.5f, 0.5f + sinf(a0) * 0.5f);
    }
}
/* surface of revolution around local y: profile (r, y) pairs from bottom to top */
static void lathe(const float *prof, int np, int sides, float vrep) {
    for (int k = 0; k < np - 1; k++) {
        float r0 = prof[k * 2], y0 = prof[k * 2 + 1], r1 = prof[k * 2 + 2], y1 = prof[k * 2 + 3];
        float dr = r1 - r0, dy = y1 - y0, l = sqrtf(dr * dr + dy * dy) + 1e-9f;
        float ny = -dr / l, nr = dy / l;
        for (int i = 0; i < sides; i++) {
            float a0 = TAU * i / sides, a1 = TAU * (i + 1) / sides;
            vec3 d0 = v3(cosf(a0), 0, sinf(a0)), d1 = v3(cosf(a1), 0, sinf(a1));
            vec3 n0 = v3(d0.x * nr, ny, d0.z * nr), n1 = v3(d1.x * nr, ny, d1.z * nr);
            vec3 p00 = v3(d0.x * r0, y0, d0.z * r0), p01 = v3(d1.x * r0, y0, d1.z * r0), p10 = v3(d0.x * r1, y1, d0.z * r1), p11 = v3(d1.x * r1, y1, d1.z * r1);
            float u0 = (float)i / sides * vrep, u1 = (float)(i + 1) / sides * vrep;
            tri_n(p00, p11, p01, n0, n1, n1, u0, y0, u1, y1, u1, y0);
            tri_n(p00, p10, p11, n0, n0, n1, u0, y0, u0, y1, u1, y1);
        }
    }
}
/* lumpy ellipsoid */
static void blob(vec3 c, float rx, float ry, float rz, int la, int lo, float lump, uint32_t seed) {
    vec3 *P = malloc(sizeof(vec3) * (la + 1) * (lo + 1)), *N = malloc(sizeof(vec3) * (la + 1) * (lo + 1));
    for (int i = 0; i <= la; i++) for (int j = 0; j <= lo; j++) {
        float th = PI * i / la, ph = TAU * j / lo;
        vec3 d = v3(sinf(th) * cosf(ph), cosf(th), sinf(th) * sinf(ph));
        float k = 1 + lump * (vnoise(d.x * 2.3f + seed, d.y * 2.3f + d.z * 1.7f) - 0.5f) * 2;
        P[i * (lo + 1) + j] = v3(c.x + d.x * rx * k, c.y + d.y * ry * k, c.z + d.z * rz * k);
    }
    for (int i = 0; i <= la; i++) for (int j = 0; j <= lo; j++) {
        int i0 = i > 0 ? i - 1 : i, i1 = i < la ? i + 1 : i, j0 = (j + lo - 1) % lo, j1 = (j + 1) % lo;
        vec3 a = v3_sub(P[i1 * (lo + 1) + j], P[i0 * (lo + 1) + j]), b = v3_sub(P[i * (lo + 1) + j1], P[i * (lo + 1) + j0]);
        vec3 n = v3_norm(v3_cross(b, a));
        if (i == 0) n = v3(0, 1, 0); if (i == la) n = v3(0, -1, 0);
        N[i * (lo + 1) + j] = n;
    }
    for (int i = 0; i < la; i++) for (int j = 0; j < lo; j++) {
        int a = i * (lo + 1) + j, b = a + 1, cc = a + lo + 1, d = cc + 1;
        float u0 = (float)j / lo, u1 = (float)(j + 1) / lo, v0 = (float)i / la, v1 = (float)(i + 1) / la;
        tri_n(P[a], P[cc], P[d], N[a], N[cc], N[d], u0, v0, u0, v1, u1, v1);
        tri_n(P[a], P[d], P[b], N[a], N[d], N[b], u0, v0, u1, v1, u1, v0);
    }
    free(P); free(N);
}
/* cutout card from a 2x2 atlas: base at b, rising along up, width along side */
static void card(vec3 b, vec3 up, vec3 side, int tile, vec3 n) {
    float u0 = (tile & 1) * 0.5f, v0 = (tile >> 1) * 0.5f, u1 = u0 + 0.5f, v1 = v0 + 0.5f;
    vec3 hs = v3_scale(side, 0.5f);
    vec3 a = v3_sub(b, hs), bb = v3_add(b, hs), c = v3_add(bb, up), d = v3_add(a, up);
    float ws = BR.wind;
    /* bottom vertices barely move in the wind, tops sway */
    BR.wind = ws * 0.15f; vert(a, n, u0 + 0.004f, v1 - 0.004f, BR.col); vert(bb, n, u1 - 0.004f, v1 - 0.004f, BR.col);
    BR.wind = ws; vert(c, n, u1 - 0.004f, v0 + 0.004f, BR.col);
    BR.wind = ws * 0.15f; vert(a, n, u0 + 0.004f, v1 - 0.004f, BR.col);
    BR.wind = ws; vert(c, n, u1 - 0.004f, v0 + 0.004f, BR.col); vert(d, n, u0 + 0.004f, v0 + 0.004f, BR.col);
    BR.wind = ws;
}
