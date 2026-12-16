/* sw_creatures.c - the crafted animals.
 *   bottlenose dolphins: a lofted body with rostrum, melon, dark dorsal cape, pale belly, falcate dorsal fin,
 *     pectoral flippers and flukes, rebuilt every frame so the whole spine can flex with each fluke beat
 *   fish: one template per species (Atlantic mackerel, herring, European sea bass, pollack, cuckoo wrasse,
 *     ballan wrasse) with species-true proportions and fins, drawn instanced and patterned in the shader
 *   moon jellies: a pulsing glassy bell with four violet gonad rings and a fringe of tentacles */

/* ---------------------------------------------------------------- fish templates */
typedef struct { float p[3], n[3], uv[2]; } FV;
typedef struct { FV *v; int n, cap; } fmesh;
static void fpush(fmesh *m, vec3 p, vec3 n, float u, float v) {
    if (m->n == m->cap) { m->cap = m->cap ? m->cap * 2 : 1024; m->v = realloc(m->v, sizeof(FV) * m->cap); }
    FV *o = &m->v[m->n++]; o->p[0] = p.x; o->p[1] = p.y; o->p[2] = p.z; o->n[0] = n.x; o->n[1] = n.y; o->n[2] = n.z; o->uv[0] = u; o->uv[1] = v;
}
enum { SP_MACKEREL, SP_HERRING, SP_BASS, SP_POLLACK, SP_CUCKOO, SP_BALLAN, SP_JELLY, NSP };
static const char *SP_NAME[NSP] = { "Atlantic mackerel", "Atlantic herring", "European sea bass", "pollack", "cuckoo wrasse", "ballan wrasse", "moon jelly" };
typedef struct { float D, W, span, fork; float fins[4][3]; float anal[3]; int finlets; float blunt, jaw; float bend, waves; } fspec;
static const fspec FSPEC[6] = {
    /* D     W     span  fork   dorsals {s0, s1, h}                                     anal              finlets blunt jaw  bend  waves */
    { 0.17f, 0.11f, 0.30f, 0.75f, { { 0.58f, 0.70f, 0.10f }, { 0.36f, 0.43f, 0.05f } }, { 0.35f, 0.42f, 0.045f }, 5, 0.0f, 0, 0.07f, 5.5f },
    { 0.20f, 0.085f, 0.27f, 0.65f, { { 0.45f, 0.58f, 0.08f } },                          { 0.17f, 0.30f, 0.03f }, 0, 0.1f, 0.01f, 0.08f, 5.0f },
    { 0.25f, 0.12f, 0.28f, 0.3f, { { 0.50f, 0.68f, 0.11f }, { 0.30f, 0.47f, 0.075f } }, { 0.24f, 0.38f, 0.065f }, 0, 0.15f, 0.01f, 0.06f, 4.5f },
    { 0.22f, 0.12f, 0.26f, 0.12f, { { 0.56f, 0.70f, 0.07f }, { 0.34f, 0.52f, 0.05f }, { 0.16f, 0.31f, 0.04f } }, { 0.18f, 0.45f, 0.045f }, 0, 0.1f, 0.03f, 0.06f, 4.5f },
    { 0.23f, 0.11f, 0.22f, -0.3f, { { 0.24f, 0.78f, 0.065f } },                         { 0.20f, 0.45f, 0.05f }, 0, 0.0f, 0.0f, 0.09f, 4.0f },
    { 0.30f, 0.14f, 0.24f, -0.25f, { { 0.22f, 0.80f, 0.07f } },                         { 0.20f, 0.42f, 0.06f }, 0, 0.35f, 0.0f, 0.07f, 4.0f },
};
static float fish_g(float s, float blunt) {   /* body depth profile, 0 at the snout */
    float g = powf(sinf(PI * powf(clampf(s, 0, 1), 0.85f + blunt * 0.4f)), 0.8f - blunt * 0.3f);
    return fmaxf(g, 0.11f * (1 - s));
}
static void fin_fan(fmesh *m, const vec3 *pts, int n) {
    for (int i = 1; i < n - 1; i++) {
        vec3 a = pts[0], b = pts[i], c = pts[i + 1];
        vec3 nn = v3_norm(v3_cross(v3_sub(b, a), v3_sub(c, a)));
        if (nn.x < -0.5f) nn = v3_scale(nn, -1);
        fpush(m, a, nn, 0.5f, 2); fpush(m, b, nn, 0.5f, 2); fpush(m, c, nn, 0.5f, 2);
    }
}
static void build_fish(fmesh *m, int sp) {
    const fspec *f = &FSPEC[sp];
    const int NS = 16, NA = 12;
    float s0 = 0.06f;
    #define FP(s, a, P, N) do { float _g = fish_g(s, f->blunt), _h = f->D * 0.5f * _g, _w = f->W * 0.5f * _g * (0.45f + 0.55f * (s)); \
        float _yc = f->D * 0.06f * sinf(PI * (s)) - ((s) > 0.92f ? f->jaw * ((s) - 0.92f) * 10 : 0); \
        P = v3(_w * sinf(a), _yc + _h * cosf(a), (s) - 0.5f); N = v3_norm(v3(sinf(a) / fmaxf(_w, 1e-3f), cosf(a) / fmaxf(_h, 1e-3f), 0.0f)); } while (0)
    for (int i = 0; i < NS; i++) for (int j = 0; j < NA; j++) {
        float sa = s0 + (1 - s0) * i / NS, sb = s0 + (1 - s0) * (i + 1) / NS;
        sa = s0 + (1 - s0) * (1 - (1 - (float)i / NS) * (1 - (float)i / NS) * 0.3f - (float)i / NS * 0.7f * 0) ; sa = s0 + (1 - s0) * (float)i / NS;
        float a0 = TAU * j / NA, a1 = TAU * (j + 1) / NA;
        vec3 p00, p01, p10, p11, n00, n01, n10, n11;
        FP(sa, a0, p00, n00); FP(sa, a1, p01, n01); FP(sb, a0, p10, n10); FP(sb, a1, p11, n11);
        float v0 = 1 - fabsf(remainderf(a0, TAU)) / PI, v1 = 1 - fabsf(remainderf(a1, TAU)) / PI;
        fpush(m, p00, n00, sa, v0); fpush(m, p11, n11, sb, v1); fpush(m, p10, n10, sb, v0);
        fpush(m, p00, n00, sa, v0); fpush(m, p01, n01, sa, v1); fpush(m, p11, n11, sb, v1);
    }
    /* tail: forked, emarginate or rounded */
    {
        float zp = s0 - 0.5f, hh = f->span * 0.5f, L = 0.17f;
        vec3 pts[12]; int n = 0;
        pts[n++] = v3(0, 0, zp + 0.02f);
        pts[n++] = v3(0, -0.025f, zp + 0.01f);
        if (f->fork >= 0) {
            pts[n++] = v3(0, -hh, zp - L); pts[n++] = v3(0, -hh * 0.4f, zp - L + f->fork * L * 0.6f);
            pts[n++] = v3(0, 0, zp - L + f->fork * L * 0.85f);
            pts[n++] = v3(0, hh * 0.4f, zp - L + f->fork * L * 0.6f); pts[n++] = v3(0, hh, zp - L);
        } else {
            for (int k = 0; k <= 6; k++) { float a = -1.2f + 2.4f * k / 6; pts[n++] = v3(0, sinf(a) * hh * 0.9f, zp - L * (0.75f + 0.25f * cosf(a)) * (1 - f->fork * 0.4f)); }
        }
        pts[n++] = v3(0, 0.025f, zp + 0.01f);
        fin_fan(m, pts, n);
    }
    /* dorsal and anal fins along the midline */
    for (int k = 0; k < 4; k++) {
        const float *d = f->fins[k]; if (d[2] <= 0) continue;
        vec3 pts[10]; int n = 0; float sa = d[0], sb = d[1];
        float ya = f->D * 0.5f * fish_g(sa, f->blunt) * 0.92f + f->D * 0.06f * sinf(PI * sa), yb = f->D * 0.5f * fish_g(sb, f->blunt) * 0.92f + f->D * 0.06f * sinf(PI * sb);
        pts[n++] = v3(0, ya - 0.01f, sa - 0.5f);
        pts[n++] = v3(0, yb - 0.01f, sb - 0.5f);
        if (sp == SP_BASS && k == 0) {   /* the spiny first dorsal: a row of spines */
            for (int q = 0; q < 6; q++) { float t = q / 5.0f, s = sb + (sa - sb) * t; pts[n++] = v3(0, (yb + (ya - yb) * t) + d[2] * (q & 1 ? 0.7f : 1.0f) * sinf(PI * (0.15f + 0.8f * t)), s - 0.5f - 0.01f); }
        } else if (sb - sa > 0.3f) {     /* long low wrasse dorsal */
            pts[n++] = v3(0, yb + d[2] * 0.9f, sb - 0.5f - 0.01f); pts[n++] = v3(0, ya + d[2] * 0.6f, sa - 0.5f + 0.03f);
        } else {
            pts[n++] = v3(0, yb + d[2] * 0.95f, sb - 0.5f - 0.02f); pts[n++] = v3(0, (ya + yb) * 0.5f + d[2], (sa + sb) * 0.5f - 0.5f - 0.01f);
        }
        fin_fan(m, pts, n);
    }
    {
        const float *d = f->anal; float sa = d[0], sb = d[1];
        float ya = -f->D * 0.5f * fish_g(sa, f->blunt) * 0.92f, yb = -f->D * 0.5f * fish_g(sb, f->blunt) * 0.92f;
        vec3 pts[4] = { v3(0, ya + 0.01f, sa - 0.5f), v3(0, (ya + yb) * 0.5f - d[2], (sa + sb) * 0.5f - 0.5f - 0.02f), v3(0, yb - d[2] * 0.7f, sb - 0.5f), v3(0, yb + 0.01f, sb - 0.5f) };
        fin_fan(m, pts, 4);
    }
    for (int k = 0; k < f->finlets; k++) {   /* mackerel finlets above and below the tail stock */
        float s = 0.1f + 0.045f * k;
        for (int sg = -1; sg <= 1; sg += 2) {
            float y = sg * f->D * 0.5f * fish_g(s, 0) * 0.9f;
            vec3 pts[3] = { v3(0, y, s - 0.5f + 0.015f), v3(0, y + sg * 0.025f, s - 0.5f - 0.02f), v3(0, y, s - 0.5f - 0.015f) };
            fin_fan(m, pts, 3);
        }
    }
    /* pectoral and pelvic fins */
    for (int sg = -1; sg <= 1; sg += 2) {
        float s = 0.76f, w = f->W * 0.5f * fish_g(s, f->blunt) * 0.9f, h = f->D * 0.5f * fish_g(s, f->blunt);
        vec3 pts[4] = { v3(sg * w, -h * 0.15f, s - 0.5f), v3(sg * (w + 0.015f), -h * 0.3f, s - 0.5f - 0.03f), v3(sg * (w + 0.05f), -h * 0.55f, s - 0.5f - 0.11f), v3(sg * w, -h * 0.4f, s - 0.5f - 0.005f) };
        fin_fan(m, pts, 4);
        float s2 = 0.62f, w2 = f->W * 0.3f * fish_g(s2, f->blunt), h2 = f->D * 0.5f * fish_g(s2, f->blunt);
        vec3 p2[3] = { v3(sg * w2, -h2 * 0.9f, s2 - 0.5f), v3(sg * (w2 + 0.02f), -h2 * 1.15f, s2 - 0.5f - 0.07f), v3(sg * w2 * 0.6f, -h2 * 0.98f, s2 - 0.5f - 0.02f) };
        fin_fan(m, p2, 3);
    }
    /* eyes */
    for (int sg = -1; sg <= 1; sg += 2) {
        float s = 0.89f - f->blunt * 0.04f, g = fish_g(s, f->blunt), w = f->W * 0.5f * g * (0.45f + 0.55f * s), h = f->D * 0.5f * g;
        vec3 c = v3(sg * w * 0.93f, f->D * 0.06f * sinf(PI * s) + h * 0.3f, s - 0.5f), n = v3(sg, 0, 0);
        float r = 0.028f + f->D * 0.04f;
        for (int k = 0; k < 8; k++) {
            float a0 = TAU * k / 8, a1 = TAU * (k + 1) / 8;
            vec3 p0 = v3_add(c, v3(sg * 0.004f, cosf(a0) * r, sinf(a0) * r)), p1 = v3_add(c, v3(sg * 0.004f, cosf(a1) * r, sinf(a1) * r));
            vec3 cc = v3_add(c, v3(sg * 0.008f, 0, 0));
            fpush(m, cc, n, 0, 3); fpush(m, p0, v3_norm(v3(sg, cosf(a0) * 0.5f, sinf(a0) * 0.5f)), 0, 3); fpush(m, p1, v3_norm(v3(sg, cosf(a1) * 0.5f, sinf(a1) * 0.5f)), 0, 3);
        }
    }
    #undef FP
}
static void build_jelly(fmesh *m) {
    /* bell (diameter 1 in template units, scaled per instance) */
    const int NA = 20, NR = 6;
    for (int i = 0; i < NR; i++) for (int j = 0; j < NA; j++) {
        float t0 = (float)i / NR, t1 = (float)(i + 1) / NR, a0 = TAU * j / NA, a1 = TAU * (j + 1) / NA;
        float r0 = 0.5f * sinf(t0 * PI * 0.5f), r1 = 0.5f * sinf(t1 * PI * 0.5f), y0 = 0.16f * cosf(t0 * PI * 0.5f), y1 = 0.16f * cosf(t1 * PI * 0.5f);
        vec3 p00 = v3(cosf(a0) * r0, y0, sinf(a0) * r0), p01 = v3(cosf(a1) * r0, y0, sinf(a1) * r0), p10 = v3(cosf(a0) * r1, y1, sinf(a0) * r1), p11 = v3(cosf(a1) * r1, y1, sinf(a1) * r1);
        vec3 n00 = v3_norm(v3(p00.x, p00.y * 3 + 0.01f, p00.z)), n01 = v3_norm(v3(p01.x, p01.y * 3 + 0.01f, p01.z)), n10 = v3_norm(v3(p10.x, p10.y * 3, p10.z)), n11 = v3_norm(v3(p11.x, p11.y * 3, p11.z));
        fpush(m, p00, n00, 0, 1); fpush(m, p10, n10, 0, 1); fpush(m, p11, n11, 0, 1);
        fpush(m, p00, n00, 0, 1); fpush(m, p11, n11, 0, 1); fpush(m, p01, n01, 0, 1);
    }
    /* four gonad rings: horseshoes seen through the bell */
    for (int g = 0; g < 4; g++) {
        float ca = TAU * g / 4 + 0.785f;
        vec3 c = v3(cosf(ca) * 0.15f, 0.1f, sinf(ca) * 0.15f);
        for (int k = 0; k < 10; k++) {
            float a0 = TAU * k / 10, a1 = TAU * (k + 1) / 10;
            float ri = 0.05f, ro = 0.085f;
            vec3 i0 = v3_add(c, v3(cosf(a0) * ri, 0, sinf(a0) * ri)), i1 = v3_add(c, v3(cosf(a1) * ri, 0, sinf(a1) * ri));
            vec3 o0 = v3_add(c, v3(cosf(a0) * ro, 0, sinf(a0) * ro)), o1 = v3_add(c, v3(cosf(a1) * ro, 0, sinf(a1) * ro));
            vec3 n = v3(0, 1, 0);
            fpush(m, i0, n, 0, 4); fpush(m, o0, n, 0, 4); fpush(m, o1, n, 0, 4);
            fpush(m, i0, n, 0, 4); fpush(m, o1, n, 0, 4); fpush(m, i1, n, 0, 4);
        }
    }
    /* fringe tentacles and four frilly oral arms */
    for (int k = 0; k < 32; k++) {
        float a = TAU * k / 32; vec3 b = v3(cosf(a) * 0.49f, 0.0f, sinf(a) * 0.49f), t = v3(cosf(a) * 0.5f, -0.35f, sinf(a) * 0.5f);
        vec3 s = v3(-sinf(a) * 0.006f, 0, cosf(a) * 0.006f), n = v3(cosf(a), 0, sinf(a));
        fpush(m, v3_sub(b, s), n, 0, 3); fpush(m, v3_add(b, s), n, 0, 3); fpush(m, t, n, 0, 3);
    }
    for (int k = 0; k < 4; k++) {
        float a = TAU * k / 4; vec3 b = v3(0, 0.05f, 0), t = v3(cosf(a) * 0.08f, -0.4f, sinf(a) * 0.08f);
        vec3 s = v3(-sinf(a) * 0.04f, 0, cosf(a) * 0.04f), n = v3(cosf(a), 0, sinf(a));
        fpush(m, v3_sub(b, s), n, 0, 3); fpush(m, v3_add(b, s), n, 0, 3); fpush(m, t, n, 0, 3);
    }
}

/* ---------------------------------------------------------------- the dolphin */
typedef struct {
    vec3 pos, fwd, up, right;
    float len, phase, amp, turn, flip, calf;   /* flip: pectoral angle; calf: 1 = paler, chubbier */
} dpose;

static vec3 DCOL_CAPE, DCOL_FLANK, DCOL_BELLY;
/* half-width, upper and lower half-height and centre offset along the body (fractions of length) */
static const float DPROF[][5] = {
    /* s      W       Hu      Hd     yc */
    { 0.000f, 0.008f, 0.007f, 0.008f, -0.024f },
    { 0.020f, 0.016f, 0.013f, 0.015f, -0.025f },
    { 0.045f, 0.024f, 0.020f, 0.022f, -0.025f },
    { 0.062f, 0.030f, 0.030f, 0.026f, -0.022f },
    { 0.085f, 0.048f, 0.060f, 0.040f, -0.008f },
    { 0.130f, 0.072f, 0.086f, 0.064f, 0.006f },
    { 0.200f, 0.095f, 0.099f, 0.087f, 0.002f },
    { 0.280f, 0.113f, 0.112f, 0.108f, 0.000f },
    { 0.380f, 0.119f, 0.118f, 0.116f, 0.000f },
    { 0.500f, 0.108f, 0.108f, 0.106f, 0.002f },
    { 0.620f, 0.078f, 0.088f, 0.080f, 0.004f },
    { 0.740f, 0.040f, 0.058f, 0.052f, 0.003f },
    { 0.860f, 0.020f, 0.032f, 0.028f, 0.000f },
    { 0.950f, 0.014f, 0.018f, 0.016f, 0.000f },
    { 1.000f, 0.008f, 0.008f, 0.008f, 0.000f },
};
static void dprof(float s, float *w, float *hu, float *hd, float *yc) {
    int n = sizeof DPROF / sizeof DPROF[0], k = 0;
    while (k < n - 2 && DPROF[k + 1][0] < s) k++;
    float t = clampf((s - DPROF[k][0]) / (DPROF[k + 1][0] - DPROF[k][0]), 0, 1);
    t = t * t * (3 - 2 * t) * 0.5f + t * 0.5f;
    *w = lerpf(DPROF[k][1], DPROF[k + 1][1], t); *hu = lerpf(DPROF[k][2], DPROF[k + 1][2], t);
    *hd = lerpf(DPROF[k][3], DPROF[k + 1][3], t); *yc = lerpf(DPROF[k][4], DPROF[k + 1][4], t);
}
/* spine point (local: x right, y up, z forward) with the fluke-beat flex and turn curve */
static vec3 dspine(const dpose *P, float s) {
    float e = powf(smoothstepf(0.3f, 1.0f, s), 1.4f);
    float y = P->amp * e * sinf(P->phase - s * 3.2f) - P->amp * 0.12f * (1 - s) * sinf(P->phase + 0.6f);
    float x = P->turn * (s - 0.35f) * fabsf(s - 0.35f) * 0.6f;
    return v3(x * P->len, y * P->len, (0.42f - s) * P->len);
}
static vec3 dworld(const dpose *P, vec3 l) { return v3_add(P->pos, v3_add(v3_scale(P->right, l.x), v3_add(v3_scale(P->up, l.y), v3_scale(P->fwd, l.z)))); }
static vec3 dworldn(const dpose *P, vec3 n) { return v3_norm(v3_add(v3_scale(P->right, n.x), v3_add(v3_scale(P->up, n.y), v3_scale(P->fwd, n.z)))); }
static vec3 dcolour(float s, float a, float calf) {
    /* a: 0 = top midline, PI = belly midline */
    float cape = 0.75f + 0.55f * smoothstepf(0.2f, 0.45f, s) - 0.35f * smoothstepf(0.6f, 0.85f, s);
    cape += 0.12f * sinf(s * 40.0f) * smoothstepf(0.3f, 0.5f, s) * smoothstepf(0.7f, 0.5f, s) * 0.3f;
    float belly = 1.88f - 0.12f * smoothstepf(0.25f, 0.45f, s) + 0.25f * smoothstepf(0.7f, 0.95f, s);
    if (s < 0.1f) { cape = 1.25f; belly = 1.75f; }   /* rostrum: grey above, pale lower jaw */
    vec3 c = v3_lerp(DCOL_CAPE, DCOL_FLANK, smoothstepf(cape - 0.18f, cape + 0.18f, a));
    c = v3_lerp(c, DCOL_BELLY, smoothstepf(belly - 0.2f, belly + 0.2f, a));
    /* spinal blaze: a pale sweep up the flank under the dorsal fin */
    float blaze = smoothstepf(0.12f, 0.0f, fabsf(s - 0.55f - (a - 1.2f) * 0.15f)) * smoothstepf(0.9f, 1.3f, a) * smoothstepf(1.9f, 1.5f, a);
    c = v3_lerp(c, v3_lerp(DCOL_FLANK, DCOL_BELLY, 0.45f), blaze * 0.6f);
    /* eye-to-flipper stripe and the mouth line */
    float stripe = smoothstepf(0.04f, 0.0f, fabsf(a - (1.45f + (s - 0.13f) * 2.2f))) * smoothstepf(0.11f, 0.14f, s) * smoothstepf(0.29f, 0.25f, s);
    c = v3_lerp(c, DCOL_CAPE, stripe * 0.7f);
    if (s < 0.1f) c = v3_lerp(c, v3_scale(DCOL_CAPE, 0.5f), smoothstepf(0.07f, 0.0f, fabsf(a - 1.62f)) * 0.8f);
    if (calf > 0) c = v3_lerp(c, DCOL_FLANK, calf * 0.35f);
    return c;
}
static void dfin(const dpose *P, const vec3 *lead, const vec3 *trail, int n, vec3 side, float thick, vec3 col) {
    /* a thin two-faced fin between a leading and a trailing edge polyline (local coords) */
    for (int f = -1; f <= 1; f += 2) {
        vec3 nn = dworldn(P, v3_scale(side, (float)f));
        for (int k = 0; k < n - 1; k++) {
            float t0 = thick * (1 - (float)k / (n - 1)), t1 = thick * (1 - (float)(k + 1) / (n - 1));
            vec3 o0 = v3_scale(side, f * t0), o1 = v3_scale(side, f * t1);
            vec3 a = dworld(P, lead[k]), b = dworld(P, v3_add(v3_lerp(lead[k], trail[k], 0.5f), o0)), c = dworld(P, trail[k]);
            vec3 d = dworld(P, lead[k + 1]), e = dworld(P, v3_add(v3_lerp(lead[k + 1], trail[k + 1], 0.5f), o1)), g = dworld(P, trail[k + 1]);
            float u0 = (float)k / n, u1 = (float)(k + 1) / n;
            vert(a, nn, u0, 0, col); vert(e, nn, u1, 0.5f, col); vert(b, nn, u0, 0.5f, col);
            vert(a, nn, u0, 0, col); vert(d, nn, u1, 0, col); vert(e, nn, u1, 0.5f, col);
            vert(b, nn, u0, 0.5f, col); vert(e, nn, u1, 0.5f, col); vert(g, nn, u1, 1, col);
            vert(b, nn, u0, 0.5f, col); vert(g, nn, u1, 1, col); vert(c, nn, u0, 1, col);
        }
    }
}
static void dolphin_mesh(mesh *m, const dpose *P) {
    BR.m = m; br_reset(); br_paint(v3(1, 1, 1), L_SKIN, M_GLOSS);
    const int NS = 34, NA = 18;
    static vec3 RP[35][19], RN[35][19]; static float RS_[35];
    float L = P->len, chub = 1 + P->calf * 0.12f;
    for (int i = 0; i <= NS; i++) {
        float t = (float)i / NS, s = t < 0.3f ? t * t / 0.3f * 0.5f + t * 0.5f : t;   /* denser at the head */
        s = clampf(t * t * 0.35f + t * 0.65f, 0, 1);
        RS_[i] = s;
        float w, hu, hd, yc; dprof(s, &w, &hu, &hd, &yc); w *= chub; hu *= chub; hd *= chub;
        vec3 c = dspine(P, s), c2 = dspine(P, fminf(s + 0.01f, 1)), c1 = dspine(P, fmaxf(s - 0.01f, 0));
        vec3 tg = v3_norm(v3_sub(c1, c2));                       /* forward along the body */
        vec3 up = v3_norm(v3_sub(v3(0, 1, 0), v3_scale(tg, tg.y)));
        vec3 rt = v3_cross(up, tg);
        for (int j = 0; j <= NA; j++) {
            float a = PI * 2 * j / NA;                            /* 0 top, PI bottom, around via the right side */
            float ca = cosf(a), sa = sinf(a);
            float h = ca > 0 ? hu : hd;
            /* melon bulge: a rounder forehead */
            vec3 o = v3_add(v3_scale(rt, w * L * sa), v3_scale(up, (yc + h * ca) * L));
            RP[i][j] = v3_add(c, o);
            RN[i][j] = v3_norm(v3_add(v3_scale(rt, sa / fmaxf(w, 1e-3f)), v3_scale(up, ca / fmaxf(h, 1e-3f))));
            if (i == 0) RN[i][j] = v3_norm(v3_add(RN[i][j], v3_scale(tg, 3)));
        }
    }
    for (int i = 0; i < NS; i++) for (int j = 0; j < NA; j++) {
        float a0 = PI * 2 * j / NA, a1 = PI * 2 * (j + 1) / NA;
        float aa0 = a0 > PI ? TAU - a0 : a0, aa1 = a1 > PI ? TAU - a1 : a1;
        vec3 c00 = dcolour(RS_[i], aa0, P->calf), c01 = dcolour(RS_[i], aa1, P->calf), c10 = dcolour(RS_[i + 1], aa0, P->calf), c11 = dcolour(RS_[i + 1], aa1, P->calf);
        vec3 p00 = dworld(P, RP[i][j]), p01 = dworld(P, RP[i][j + 1]), p10 = dworld(P, RP[i + 1][j]), p11 = dworld(P, RP[i + 1][j + 1]);
        vec3 n00 = dworldn(P, RN[i][j]), n01 = dworldn(P, RN[i][j + 1]), n10 = dworldn(P, RN[i + 1][j]), n11 = dworldn(P, RN[i + 1][j + 1]);
        float u0 = RS_[i] * 3, u1 = RS_[i + 1] * 3, v0 = (float)j / NA, v1 = (float)(j + 1) / NA;
        vert(p00, n00, u0, v0, c00); vert(p10, n10, u1, v0, c10); vert(p11, n11, u1, v1, c11);
        vert(p00, n00, u0, v0, c00); vert(p11, n11, u1, v1, c11); vert(p01, n01, u0, v1, c01);
    }
    /* eyes: small glossy domes behind the gape */
    for (int sg = -1; sg <= 1; sg += 2) {
        float s = 0.125f, w, hu, hd, yc; dprof(s, &w, &hu, &hd, &yc);
        vec3 c = dspine(P, s); c.x += sg * w * L * 0.93f; c.y += (yc + 0.0f) * L - 0.002f * L;
        BR.mat = M_EYE;
        float r = 0.011f * L;
        for (int k = 0; k < 8; k++) {
            float a0 = TAU * k / 8, a1 = TAU * (k + 1) / 8;
            vec3 q0 = v3(c.x + sg * 0.002f * L, c.y + cosf(a0) * r, c.z + sinf(a0) * r * 1.3f), q1 = v3(c.x + sg * 0.002f * L, c.y + cosf(a1) * r, c.z + sinf(a1) * r * 1.3f);
            vec3 cc = v3(c.x + sg * 0.006f * L, c.y, c.z);
            vec3 nc = dworldn(P, v3((float)sg, 0, 0)), n0 = dworldn(P, v3((float)sg, cosf(a0) * 0.7f, sinf(a0) * 0.7f)), n1 = dworldn(P, v3((float)sg, cosf(a1) * 0.7f, sinf(a1) * 0.7f));
            if (sg > 0) { vert(dworld(P, cc), nc, 0, 0, DCOL_CAPE); vert(dworld(P, q1), n1, 0, 0, DCOL_CAPE); vert(dworld(P, q0), n0, 0, 0, DCOL_CAPE); }
            else { vert(dworld(P, cc), nc, 0, 0, DCOL_CAPE); vert(dworld(P, q0), n0, 0, 0, DCOL_CAPE); vert(dworld(P, q1), n1, 0, 0, DCOL_CAPE); }
        }
        BR.mat = M_GLOSS;
    }
    /* blowhole: a dark crescent on the crown */
    {
        float s = 0.19f, w, hu, hd, yc; dprof(s, &w, &hu, &hd, &yc);
        vec3 c = dspine(P, s); c.y += (yc + hu) * L * chub + 0.002f;
        vec3 n = dworldn(P, v3(0, 1, 0)); vec3 dk = v3_scale(DCOL_CAPE, 0.25f);
        for (int k = 0; k < 6; k++) {
            float a0 = PI * k / 6, a1 = PI * (k + 1) / 6, r = 0.012f * L;
            vec3 q0 = v3(c.x + cosf(a0) * r, c.y, c.z - sinf(a0) * r * 0.5f), q1 = v3(c.x + cosf(a1) * r, c.y, c.z - sinf(a1) * r * 0.5f);
            vert(dworld(P, c), n, 0, 0, dk); vert(dworld(P, q0), n, 0, 0, dk); vert(dworld(P, q1), n, 0, 0, dk);
        }
    }
    /* falcate dorsal fin */
    {
        const int NF = 7; vec3 lead[7], trail[7];
        float sb0 = 0.40f, sb1 = 0.56f, H = 0.11f * L;
        for (int k = 0; k < NF; k++) {
            float t = (float)k / (NF - 1);
            float s_l = sb0 + (0.66f - sb0) * powf(t, 1.6f), s_t = sb1 + (0.66f - sb1) * powf(t, 0.6f) - 0.05f * sinf(PI * t);
            float w, hu, hd, yc;
            dprof(s_l, &w, &hu, &hd, &yc); vec3 a = dspine(P, s_l); a.y += (yc + hu) * L * chub * 0.95f + H * t;
            dprof(s_t, &w, &hu, &hd, &yc); vec3 b = dspine(P, s_t); b.y += (yc + hu) * L * chub * 0.95f + H * t * (t < 1 ? 0.97f : 1);
            if (k == NF - 1) b = a;
            lead[k] = a; trail[k] = b;
        }
        dfin(P, lead, trail, NF, v3(1, 0, 0), 0.014f * L, v3_scale(DCOL_CAPE, 0.8f));
    }
    /* flukes: horizontal, swept, notched, pitched with the beat */
    {
        vec3 c = dspine(P, 0.985f), c1 = dspine(P, 0.95f);
        vec3 tg = v3_norm(v3_sub(c1, c));
        float lag = -P->amp * 2.2f * cosf(P->phase - 3.2f);
        vec3 fw = v3_norm(v3(tg.x, tg.y + lag * 0.5f, tg.z));
        vec3 rt = v3_norm(v3_cross(v3(0, 1, 0), fw)); vec3 upv = v3_cross(fw, rt);
        const int NF = 6;
        for (int sg = -1; sg <= 1; sg += 2) {
            vec3 lead[6], trail[6];
            for (int k = 0; k < NF; k++) {
                float t = (float)k / (NF - 1), span = 0.14f * L * t;
                float bl = 0.05f * L * (1 - t) - 0.09f * L * t * t;                /* leading edge sweeps back */
                float bt = -0.035f * L * (1 - t) * (1 - t) - 0.075f * L * t + 0.012f * L * sinf(PI * t);   /* trailing edge with the notch */
                if (k == NF - 1) bt = bl;
                lead[k] = v3_add(c, v3_add(v3_scale(rt, sg * span), v3_scale(fw, bl)));
                trail[k] = v3_add(c, v3_add(v3_scale(rt, sg * span), v3_scale(fw, bt - (k == 0 ? 0.0f : 0))));
            }
            dfin(P, lead, trail, NF, upv, 0.01f * L, v3_lerp(DCOL_CAPE, DCOL_FLANK, 0.2f));
        }
    }
    /* pectoral flippers */
    for (int sg = -1; sg <= 1; sg += 2) {
        float s = 0.27f, w, hu, hd, yc; dprof(s, &w, &hu, &hd, &yc);
        vec3 c = dspine(P, s); c.x += sg * w * L * chub * 0.85f; c.y += (yc - hd * 0.5f) * L;
        float fl = P->flip;
        vec3 out = v3_norm(v3(sg * cosf(0.55f + fl), -sinf(0.55f + fl), -0.75f));
        vec3 chord = v3(0, 0.15f, 1);
        const int NF = 5; vec3 lead[5], trail[5];
        for (int k = 0; k < NF; k++) {
            float t = (float)k / (NF - 1), len = 0.15f * L * t, ch = 0.05f * L * (1 - t * t * 0.8f);
            vec3 b = v3_add(c, v3_scale(out, len));
            lead[k] = v3_add(b, v3_scale(chord, ch * 0.5f)); trail[k] = v3_sub(b, v3_scale(chord, ch * 0.5f + 0.012f * L * t));
            if (k == NF - 1) trail[k] = lead[k] = b;
        }
        dfin(P, lead, trail, NF, v3_norm(v3_cross(out, chord)), 0.008f * L, v3_scale(DCOL_CAPE, 0.75f));
    }
    BR.m = &WM;
}
