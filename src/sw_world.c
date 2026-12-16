/* sw_world.c - the cove: a seabed heightfield running from a sandy beach and chalk-grey cliffs out to a deep
 * blue drop-off, with a kelp forest, a seagrass meadow, a boulder reef, a sea arch, a sea stack and a sunken
 * trawler. Every mesh is crafted here at start-up. Sea level is y = 0. */

#define WX0 (-200.0f)
#define WZ0 (-200.0f)
#define WSIZE 400.0f
#define TG 161
#define TSTEP (WSIZE / (TG - 1))

static float G_WAVE = 1.0f;     /* swell height scale (uSky.w) */
static float wave_h(float x, float z, float t) {
    return (0.30f * sinf(x * 0.38f + z * 0.21f + t * 2.06f) + 0.17f * sinf(x * -0.27f + z * 0.52f + t * 2.39f)
          + 0.07f * sinf(x * 0.93f + z * -0.44f + t * 3.17f) + 0.035f * sinf(x * -1.3f + z * -1.1f + t * 4.08f)) * G_WAVE;
}

typedef struct { float x, z, r; } zone;
static const zone Z_KELP = { -58, -52, 34 }, Z_GRASS = { 38, -68, 26 }, Z_REEF = { 78, -12, 30 }, Z_WRECK = { -22, 62, 20 },
                  Z_ARCH = { -102, 8, 18 }, Z_DEEP = { 10, 150, 60 }, Z_STACK = { 115, -62, 10 };
static float zone_w(const zone *z, float x, float y) { float dx = x - z->x, dy = y - z->z; return smoothstepf(z->r, z->r * 0.55f, sqrtf(dx * dx + dy * dy)); }

static float coast_z(float x) { return -95 + 16 * sinf(x * 0.017f + 1.0f) + 7 * sinf(x * 0.047f + 2.0f); }
static float cove_w(float x) { return smoothstepf(-48, -30, x) * smoothstepf(32, 16, x); }
static float ridge(float x, float z) { float n = vnoise(x, z); n = 1 - fabsf(2 * n - 1); return n * n * n; }

static float terrain_eval(float x, float z, float *rockw, float *shingw, float *weedw) {
    float s = z - coast_z(x), h, rk = 0, sh = 0, wd = 0;
    if (s < 0) {   /* land: beach, then the cliffs and the downs above */
        float b = -s, cove = cove_w(x);
        float top = 20 + 9 * fbm2(x * 0.018f + 3, z * 0.018f) + 6 * zone_w(&(zone){ 62, -112, 30 }, x, z);
        float cliff = smoothstepf(1.5f, 7.0f, b) * (1 - cove) + smoothstepf(20, 42, b) * cove;
        h = b * (cove > 0.5f ? 0.07f : 0.25f) + top * cliff + (fbm2(x * 0.05f, z * 0.05f) - 0.5f) * 3 * cliff;
        h += (vnoise(x * 0.3f, z * 0.3f) - 0.5f) * 1.6f * cliff * (1 - cliff) * 4;
        h += (ridge(x * 0.11f + 3, z * 0.11f) - 0.3f) * 5.0f * smoothstepf(0.1f, 0.5f, cliff) * smoothstepf(1.0f, 0.6f, cliff);
        sh = (1 - cove) * smoothstepf(4, 1, b);
    } else {
        h = -(3.0f * (1 - expf(-s / 12)) + s * 0.11f + 14 * smoothstepf(195, 232, s));
        float fade = smoothstepf(2, 25, s);
        h += (fbm2(x * 0.03f, z * 0.03f) - 0.5f) * 3.2f * fade;
        h += (vnoise(x * 0.12f + 5, z * 0.12f) - 0.5f) * 0.8f * fade;
        float kz = zone_w(&Z_KELP, x, z), rz = zone_w(&Z_REEF, x, z), az = zone_w(&Z_ARCH, x, z), st = zone_w(&Z_STACK, x, z);
        float rr = ridge(x * 0.06f + 11, z * 0.06f);
        float rocky = fmaxf(fmaxf(kz * 0.8f, rz), fmaxf(az * 0.9f, st));
        h += rocky * (rr * 4.5f + fbm2(x * 0.15f, z * 0.15f) * 1.5f);
        rk = rocky * smoothstepf(0.25f, 0.55f, rr + fbm2(x * 0.2f, z * 0.2f) * 0.4f);
        /* low rocky shelf under the cliffs */
        float shelf = (1 - cove_w(x)) * smoothstepf(14, 2, s);
        h += shelf * ridge(x * 0.1f, z * 0.1f) * 2.5f; rk = fmaxf(rk, shelf * 0.8f);
        sh = smoothstepf(0.5f, 0.75f, fbm2(x * 0.04f + 9, z * 0.04f)) * (1 - zone_w(&Z_GRASS, x, z)) + (1 - cove_w(x)) * smoothstepf(25, 5, s) * 0.8f;
        sh = clampf(sh, 0, 1);
        wd = clampf(kz + rz * 0.6f + az * 0.5f, 0, 1) * (0.5f + 0.5f * fbm2(x * 0.1f, z * 0.1f));
        if (zone_w(&Z_GRASS, x, z) > 0) wd = fmaxf(wd, zone_w(&Z_GRASS, x, z) * 0.6f);
    }
    if (rockw) *rockw = rk; if (shingw) *shingw = sh; if (weedw) *weedw = wd;
    return h;
}
static float TH[TG * TG];
static float ground_h(float x, float z) {
    float fx = (x - WX0) / TSTEP, fz = (z - WZ0) / TSTEP;
    fx = clampf(fx, 0, TG - 1.001f); fz = clampf(fz, 0, TG - 1.001f);
    int i = (int)fx, j = (int)fz; float a = fx - i, b = fz - j;
    const float *r0 = TH + j * TG + i, *r1 = r0 + TG;
    return (r0[0] * (1 - a) + r0[1] * a) * (1 - b) + (r1[0] * (1 - a) + r1[1] * a) * b;
}

/* terrain vertices: position, normal, material weights (rock, shingle, weed) */
typedef struct { float p[3], n[3]; uint8_t w[4]; } TV;
static TV *TVS; static uint32_t *TIDX; static int ntidx;
#define TCH 8          /* 8 x 8 chunks of 20 x 20 quads */
typedef struct { int first, count; float lo[3], hi[3]; } tchunk;
static tchunk TCHUNK[TCH * TCH];
static void build_terrain(void) {
    TVS = malloc(sizeof(TV) * TG * TG);
    for (int j = 0; j < TG; j++) for (int i = 0; i < TG; i++) {
        float x = WX0 + i * TSTEP, z = WZ0 + j * TSTEP, rk, sh, wd;
        float h = terrain_eval(x, z, &rk, &sh, &wd);
        TH[j * TG + i] = h;
        TV *v = &TVS[j * TG + i]; v->p[0] = x; v->p[1] = h; v->p[2] = z;
        v->w[0] = u8c(rk); v->w[1] = u8c(sh); v->w[2] = u8c(wd); v->w[3] = 0;
    }
    for (int j = 0; j < TG; j++) for (int i = 0; i < TG; i++) {
        int i0 = i > 0 ? i - 1 : i, i1 = i < TG - 1 ? i + 1 : i, j0 = j > 0 ? j - 1 : j, j1 = j < TG - 1 ? j + 1 : j;
        vec3 n = v3_norm(v3((TH[j * TG + i0] - TH[j * TG + i1]) / ((i1 - i0) * TSTEP), 1, (TH[j0 * TG + i] - TH[j1 * TG + i]) / ((j1 - j0) * TSTEP)));
        TVS[j * TG + i].n[0] = n.x; TVS[j * TG + i].n[1] = n.y; TVS[j * TG + i].n[2] = n.z;
    }
    int q = (TG - 1) / TCH;
    TIDX = malloc(sizeof(uint32_t) * (TG - 1) * (TG - 1) * 6);
    for (int cj = 0; cj < TCH; cj++) for (int ci = 0; ci < TCH; ci++) {
        tchunk *c = &TCHUNK[cj * TCH + ci]; c->first = ntidx;
        c->lo[0] = c->lo[1] = c->lo[2] = 1e9f; c->hi[0] = c->hi[1] = c->hi[2] = -1e9f;
        for (int j = cj * q; j < (cj + 1) * q; j++) for (int i = ci * q; i < (ci + 1) * q; i++) {
            uint32_t a = j * TG + i, b = a + 1, cc = a + TG, d = cc + 1;
            if ((i + j) & 1) { TIDX[ntidx++] = a; TIDX[ntidx++] = cc; TIDX[ntidx++] = b; TIDX[ntidx++] = b; TIDX[ntidx++] = cc; TIDX[ntidx++] = d; }
            else { TIDX[ntidx++] = a; TIDX[ntidx++] = cc; TIDX[ntidx++] = d; TIDX[ntidx++] = a; TIDX[ntidx++] = d; TIDX[ntidx++] = b; }
            for (int k = 0; k < 4; k++) { uint32_t id = k == 0 ? a : k == 1 ? b : k == 2 ? cc : d; for (int e = 0; e < 3; e++) { c->lo[e] = fminf(c->lo[e], TVS[id].p[e]); c->hi[e] = fmaxf(c->hi[e], TVS[id].p[e]); } }
        }
        c->count = ntidx - c->first;
    }
}

/* ---- colliders: ellipsoids for every rock, the arch and the wreck ---- */
typedef struct { vec3 c, r; } ellip;
#define MAXE 600
static ellip ELL[MAXE]; static int nell;
static void add_coll(vec3 c, vec3 r) { if (nell < MAXE) ELL[nell++] = (ellip){ c, r }; }

static mesh WM;      /* the static world */
static void rock(vec3 c, float rx, float ry, float rz, float yaw, vec3 tint) {
    br_place(c.x, c.y, c.z, yaw, 1); br_paint(tint, L_ROCK, M_OPAQUE);
    int la = 8 + (int)(fmaxf(rx, rz) * 1.5f); if (la > 16) la = 16;
    blob(v3(0, 0, 0), rx, ry, rz, la, la * 2, 0.22f, rnd() & 1023);
    br_reset();
    float cy = cosf(yaw), sy = sinf(yaw);
    float rr = fmaxf(rx, rz) * 0.9f, rmin = fminf(rx, rz) * 0.9f; (void)cy; (void)sy;
    add_coll(c, v3((rr + rmin) * 0.5f, ry * 0.9f, (rr + rmin) * 0.5f));
}
static vec3 rock_tint(float y) {
    float k = frr(0.95f, 1.2f);
    vec3 t = y < -1 ? v3(1.0f * k, 0.98f * k, 0.92f * k) : v3(1.05f * k, 1.02f * k, 0.98f * k);
    return t;
}

/* kelp: a tough stipe up from its holdfast, a streaming canopy of blades near the surface */
static void wvert(vec3 p, vec3 n, float u, float v, vec3 col, float wind) { BR.wind = wind; vert(p, n, u, v, col); }
static void kblade(vec3 a, vec3 dir, vec3 side, float len, float wid, int tile, float w0, float w1, vec3 col) {
    /* two-segment ribbon card that droops along dir */
    float u0 = (tile & 1) * 0.5f, v0 = (tile >> 1) * 0.5f, u1 = u0 + 0.5f, v1 = v0 + 0.5f;
    vec3 n = v3_norm(v3_cross(dir, side));
    vec3 hs = v3_scale(side, wid * 0.5f);
    vec3 m = v3_add(a, v3_scale(dir, len * 0.5f)); m.y -= len * 0.08f;
    vec3 e = v3_add(a, v3_scale(dir, len)); e.y -= len * 0.22f;
    float wm = (w0 + w1) * 0.5f, vm = (v0 + v1) * 0.5f;
    vec3 A0 = v3_sub(a, v3_scale(hs, 0.4f)), A1 = v3_add(a, v3_scale(hs, 0.4f)), M0 = v3_sub(m, hs), M1 = v3_add(m, hs), E0 = v3_sub(e, hs), E1 = v3_add(e, hs);
    wvert(A0, n, u0 + 0.01f, v1 - 0.01f, col, w0); wvert(A1, n, u1 - 0.01f, v1 - 0.01f, col, w0); wvert(M1, n, u1 - 0.01f, vm, col, wm);
    wvert(A0, n, u0 + 0.01f, v1 - 0.01f, col, w0); wvert(M1, n, u1 - 0.01f, vm, col, wm); wvert(M0, n, u0 + 0.01f, vm, col, wm);
    wvert(M0, n, u0 + 0.01f, vm, col, wm); wvert(M1, n, u1 - 0.01f, vm, col, wm); wvert(E1, n, u1 - 0.01f, v0 + 0.01f, col, w1);
    wvert(M0, n, u0 + 0.01f, vm, col, wm); wvert(E1, n, u1 - 0.01f, v0 + 0.01f, col, w1); wvert(E0, n, u0 + 0.01f, v0 + 0.01f, col, w1);
}
static void kelp_plant(float x, float z, float y0) {
    /* forest kelp (Laminaria hyperborea): a stiff, epiphyte-furred stipe, a canopy of broad digitate fronds */
    float H = frr(0.3f, 0.9f);
    if (y0 + H > -1.0f) H = -1.0f - y0;
    if (H < 0.4f) return;
    vec3 col = v3(frr(0.9f, 1.05f), frr(0.85f, 1.0f), frr(0.55f, 0.7f));
    const int NS = 3, SD = 4;
    vec3 P[5]; float lean = frr(0, TAU), lw = frr(0.05f, 0.2f);
    for (int k = 0; k <= NS; k++) { float t = (float)k / NS; P[k] = v3(x + cosf(lean) * lw * H * t * t, y0 + H * t, z + sinf(lean) * lw * H * t * t); }
    vec3 sc = v3(0.62f, 0.5f, 0.36f);
    br_paint(col, L_KELP, M_OPAQUE);
    for (int k = 0; k < NS; k++) {
        float r0 = 0.06f * (1 - 0.5f * k / NS), r1 = 0.06f * (1 - 0.5f * (k + 1) / NS);
        float w0 = 0.3f * k / NS, w1 = 0.3f * (k + 1) / NS;
        for (int i = 0; i < SD; i++) {
            float a0 = TAU * i / SD, a1 = TAU * (i + 1) / SD;
            vec3 n0 = v3(cosf(a0), 0, sinf(a0)), n1 = v3(cosf(a1), 0, sinf(a1));
            vec3 p00 = v3_add(P[k], v3_scale(n0, r0)), p01 = v3_add(P[k], v3_scale(n1, r0)), p10 = v3_add(P[k + 1], v3_scale(n0, r1)), p11 = v3_add(P[k + 1], v3_scale(n1, r1));
            wvert(p00, n0, 0.75f, 0.25f, sc, w0); wvert(p11, n1, 0.76f, 0.3f, sc, w1); wvert(p01, n1, 0.76f, 0.25f, sc, w0);
            wvert(p00, n0, 0.75f, 0.25f, sc, w0); wvert(p10, n0, 0.75f, 0.3f, sc, w1); wvert(p11, n1, 0.76f, 0.3f, sc, w1);
        }
    }
    BR.mat = M_FOLIAGE;
    /* the frond: a palmate blade split into many narrow digits, all streaming down-current in the surge */
    BR.mat = M_OPAQUE;
    float cur = 0.8f + frr(-0.35f, 0.35f);
    int nd = 5 + (int)frr(0, 4);
    vec3 cw = v3(cosf(cur), 0, sinf(cur)), cs = v3(-sinf(cur), 0, cosf(cur));
    float flen = frr(0.7f, 1.2f), lift = frr(0.1f, 0.45f);
    for (int b = 0; b < nd; b++) {
        float f = (nd > 1 ? (float)b / (nd - 1) : 0.5f) - 0.5f;   /* -0.5 .. 0.5 across the fan */
        float spread = f * frr(1.3f, 1.8f);
        vec3 d0 = v3_norm(v3_add(v3_add(v3_scale(cw, cosf(spread)), v3_scale(cs, sinf(spread))), v3(0, lift + frr(-0.15f, 0.15f), 0)));
        float L = flen * frr(0.75f, 1.1f) * (1.0f - fabsf(f) * 0.35f);
        float wd = frr(0.07f, 0.12f);
        vec3 side = v3_norm(v3_cross(d0, v3(0, 1, 0)));
        vec3 pa = v3_add(P[NS], v3_scale(side, f * 0.12f));
        vec3 prev0 = v3_sub(pa, v3_scale(side, wd * 0.5f)), prev1 = v3_add(pa, v3_scale(side, wd * 0.5f));
        vec3 pc = pa, dd = d0;
        const int SEG = 2;
        for (int sg = 1; sg <= SEG; sg++) {
            float t = (float)sg / SEG;
            dd = v3_norm(v3_add(dd, v3(0, -0.28f, 0)));   /* droops toward the tip */
            pc = v3_add(pc, v3_scale(dd, L / SEG));
            float hw = wd * 0.5f * (1.0f - 0.75f * t * t);
            vec3 c0 = v3_sub(pc, v3_scale(side, hw)), c1 = v3_add(pc, v3_scale(side, hw));
            vec3 n = v3_norm(v3_cross(dd, side)); if (n.y < 0) n = v3_scale(n, -1);
            float wa = 0.3f + 0.6f * (t - 1.0f / SEG), wb = 0.3f + 0.6f * t, va = 0.32f - 0.12f * (t - 1.0f / SEG), vb = 0.32f - 0.12f * t;
            vec3 ct = v3_scale(col, 0.92f + 0.12f * t);
            wvert(prev0, n, 0.74f, va, ct, wa); wvert(prev1, n, 0.76f, va, ct, wa); wvert(c1, n, 0.76f, vb, ct, wb);
            wvert(prev0, n, 0.74f, va, ct, wa); wvert(c1, n, 0.76f, vb, ct, wb); wvert(c0, n, 0.74f, vb, ct, wb);
            prev0 = c0; prev1 = c1;
        }
    }
    BR.wind = 0;
}
/* tall kelp: a flexible stalk bowing down-current toward the light, leafy blades all the way up */
static void tall_kelp(float x, float z, float y0) {
    float H = fminf(-2.0f - y0, frr(4.0f, 11.0f));
    if (H < 2.5f) return;
    vec3 col = v3(frr(0.95f, 1.1f), frr(0.8f, 0.95f), frr(0.5f, 0.62f));
    br_paint(col, L_KELP, M_OPAQUE);
    float cur = 0.8f + frr(-0.3f, 0.3f), bow = frr(0.15f, 0.35f) * H;
    vec3 cw = v3(cosf(cur), 0, sinf(cur));
    int NSEG = 5 + (int)(H * 0.9f);
    vec3 prev = v3(x, y0, z);
    vec3 side0 = v3(-cw.z, 0, cw.x);
    for (int k = 1; k <= NSEG; k++) {
        float t = (float)k / NSEG, t0 = (float)(k - 1) / NSEG;
        vec3 p = v3(x + cw.x * bow * t * t + 0.15f * sinf(t * 7 + x), y0 + H * t, z + cw.z * bow * t * t + 0.15f * cosf(t * 6 + z));
        float wa = 0.15f + 0.85f * t0, wb = 0.15f + 0.85f * t;
        vec3 sw = v3_scale(side0, 0.035f);
        vec3 n = v3_norm(v3_cross(v3_norm(v3_sub(p, prev)), side0));
        wvert(v3_sub(prev, sw), n, 0.74f, 0.3f, col, wa); wvert(v3_add(prev, sw), n, 0.76f, 0.3f, col, wa); wvert(v3_add(p, sw), n, 0.76f, 0.25f, col, wb);
        wvert(v3_sub(prev, sw), n, 0.74f, 0.3f, col, wa); wvert(v3_add(p, sw), n, 0.76f, 0.25f, col, wb); wvert(v3_sub(p, sw), n, 0.74f, 0.25f, col, wb);
        /* blades on alternating sides, buoyant, streaming down-current */
        for (int b = 0; b < 1; b++) {
            if (t < 0.12f) continue;
            float sgn = ((k + b) & 1) ? 1.0f : -1.0f;
            vec3 bp = v3_lerp(prev, p, 0.3f + 0.5f * b);
            vec3 bd = v3_norm(v3_add(v3_add(v3_scale(cw, 0.8f), v3_scale(side0, sgn * frr(0.4f, 0.9f))), v3(0, frr(0.3f, 0.8f), 0)));
            float bl = frr(0.7f, 1.15f), bw = frr(0.2f, 0.3f);
            vec3 bs = v3_norm(v3_cross(bd, v3(0, 1, 0)));
            vec3 bm = v3_add(bp, v3_scale(bd, bl * 0.45f)), be = v3_add(bp, v3_scale(bd, bl)); be.y -= bl * 0.1f;
            vec3 bn = v3_norm(v3_cross(bd, bs)); if (bn.y < 0) bn = v3_scale(bn, -1);
            vec3 ct = v3_scale(col, frr(0.85f, 1.1f));
            vec3 m0 = v3_sub(bm, v3_scale(bs, bw * 0.5f)), m1 = v3_add(bm, v3_scale(bs, bw * 0.5f));
            float we = fminf(wb + 0.15f, 1.0f);
            wvert(bp, bn, 0.75f, 0.32f, ct, wb); wvert(m1, bn, 0.76f, 0.26f, ct, wb); wvert(m0, bn, 0.74f, 0.26f, ct, wb);
            wvert(m0, bn, 0.74f, 0.26f, ct, wb); wvert(m1, bn, 0.76f, 0.26f, ct, wb); wvert(be, bn, 0.75f, 0.2f, ct, we);
        }
        prev = p;
    }
    BR.wind = 0;
}
/* sugar kelp: long crinkled ribbons from a short stipe, lying with the surge */
static void sugar_kelp(float x, float z, float y0) {
    vec3 col = v3(frr(0.95f, 1.1f), frr(0.85f, 0.95f), frr(0.55f, 0.65f));
    br_paint(col, L_KELP, M_FOLIAGE);
    float a = frr(0, TAU);
    for (int b = 0; b < 2; b++) {
        float aa = a + frr(-0.5f, 0.5f);
        vec3 dir = v3_norm(v3(cosf(aa), frr(0.6f, 1.2f), sinf(aa)));
        vec3 side = v3_norm(v3_cross(dir, v3(0.2f, 1, 0.1f)));
        kblade(v3(x, y0, z), dir, side, frr(1.4f, 2.6f), frr(0.25f, 0.4f), 1, 0.05f, 0.9f, col);
    }
    BR.wind = 0;
}
/* eelgrass: bright ribbons in the shallows */
static void seagrass_clump(float x, float z, float y0) {
    vec3 col = v3(frr(0.55f, 0.7f), frr(0.95f, 1.0f), frr(0.45f, 0.6f));
    br_paint(col, L_KELP, M_FOLIAGE);
    int n = 5 + (int)frr(0, 4);
    for (int k = 0; k < n; k++) {
        float a = frr(0, TAU), r = frr(0, 0.25f), len = frr(0.5f, 1.1f), lean = frr(0.1f, 0.5f), fa = frr(0, TAU);
        vec3 b = v3(x + cosf(a) * r, y0 - 0.05f, z + sinf(a) * r);
        vec3 side = v3(cosf(fa) * 0.06f, 0, sinf(fa) * 0.06f);
        vec3 n0 = v3_norm(v3(-sinf(fa), 0.3f, cosf(fa)));
        vec3 dl = v3(cosf(fa + 1.57f) * lean, 1, sinf(fa + 1.57f) * lean);
        vec3 p0 = b, p1 = v3_add(b, v3_scale(dl, len * 0.5f)), p2 = v3_add(b, v3_scale(dl, len)); p2.x += dl.x * len * 0.3f; p2.z += dl.z * len * 0.3f;
        /* the ribbon samples the opaque centre of the sugar-kelp blade */
        float uu = 0.74f, w1 = 0.35f, w2 = 0.9f;
        BR.mat = M_OPAQUE;
        wvert(v3_sub(p0, side), n0, uu, 0.3f, col, 0); wvert(v3_add(p0, side), n0, uu + 0.02f, 0.3f, col, 0); wvert(v3_add(p1, side), n0, uu + 0.02f, 0.2f, col, w1);
        wvert(v3_sub(p0, side), n0, uu, 0.3f, col, 0); wvert(v3_add(p1, side), n0, uu + 0.02f, 0.2f, col, w1); wvert(v3_sub(p1, side), n0, uu, 0.2f, col, w1);
        vec3 s2 = v3_scale(side, 0.6f);
        wvert(v3_sub(p1, side), n0, uu, 0.2f, col, w1); wvert(v3_add(p1, side), n0, uu + 0.02f, 0.2f, col, w1); wvert(v3_add(p2, s2), n0, uu + 0.02f, 0.1f, col, w2);
        wvert(v3_sub(p1, side), n0, uu, 0.2f, col, w1); wvert(v3_add(p2, s2), n0, uu + 0.02f, 0.1f, col, w2); wvert(v3_sub(p2, s2), n0, uu, 0.1f, col, w2);
    }
    BR.wind = 0;
}
static void weed_card(vec3 b, int tile, float sz, vec3 col) {
    br_paint(col, L_KELP, M_FOLIAGE);
    float a = frr(0, TAU);
    for (int k = 0; k < 2; k++) {
        float aa = a + k * 1.57f;
        vec3 side = v3(cosf(aa) * sz, 0, sinf(aa) * sz), n = v3n(-sinf(aa), 0.2f, cosf(aa));
        float u0 = (tile & 1) * 0.5f, v0 = (tile >> 1) * 0.5f, u1 = u0 + 0.5f, v1 = v0 + 0.5f;
        vec3 hs = v3_scale(side, 0.5f), up = v3(frr(-0.1f, 0.1f) * sz, sz, frr(-0.1f, 0.1f) * sz);
        vec3 A = v3_sub(b, hs), B = v3_add(b, hs), C = v3_add(B, up), D = v3_add(A, up);
        wvert(A, n, u0, v1, col, 0); wvert(B, n, u1, v1, col, 0); wvert(C, n, u1, v0, col, 0.45f);
        wvert(A, n, u0, v1, col, 0); wvert(C, n, u1, v0, col, 0.45f); wvert(D, n, u0, v0, col, 0.45f);
    }
    BR.wind = 0;
}

/* ---- the sunken trawler, built in its own frame then rolled onto its side ---- */
static void xform_from(int first, vec3 at, float yaw, float roll, float pitch) {
    float cr = cosf(roll), sr = sinf(roll), cy = cosf(yaw), sy = sinf(yaw), cp = cosf(pitch), sp = sinf(pitch);
    for (int i = first; i < WM.n; i++) {
        V *v = &WM.v[i];
        for (int k = 0; k < 2; k++) {
            float *q = k ? v->n : v->p;
            float x = q[0], y = q[1], z = q[2];
            float x1 = x * cr - y * sr, y1 = x * sr + y * cr; x = x1; y = y1;            /* roll about the keel (z) */
            float y2 = y * cp + z * sp, z2 = -y * sp + z * cp; y = y2; z = z2;              /* pitch bow-down */
            float x3 = x * cy + z * sy, z3 = -x * sy + z * cy; x = x3; z = z3;              /* heading */
            if (!k) { x += at.x; y += at.y; z += at.z; }
            q[0] = x; q[1] = y; q[2] = z;
        }
    }
}
static void hull_pt(float u, float a, vec3 *p, vec3 *n) {
    float beam = 2.4f * powf(sinf(PI * (0.12f + 0.86f * u)), 0.55f), dep = 2.3f * (0.75f + 0.25f * sinf(PI * u * 0.9f + 0.2f));
    float sheer = 0.5f * (u - 0.4f) * (u - 0.4f) * 3;
    float ca = cosf(a), sa = sinf(a);
    *p = v3(beam * sa, -dep * powf(fabsf(ca), 1.2f) + sheer, (u - 0.5f) * 15);
    *n = v3_norm(v3(sa / beam, ca / dep, 0));
}
static void build_wreck(void) {
    int first = WM.n;
    const int NU = 22, NA = 10;
    for (int i = 0; i < NU; i++) for (int j = 0; j < NA; j++) {
        float u0 = (float)i / NU, u1 = (float)(i + 1) / NU, a0 = -PI / 2 + PI * j / NA, a1 = -PI / 2 + PI * (j + 1) / NA;
        if (u0 > 0.55f && u0 < 0.72f && a0 > 0.2f && a0 < 1.3f) continue;     /* the breach in her starboard side */
        int band = j == NA - 1 || j == 0;
        br_paint(band ? v3(0.35f, 0.42f, 0.55f) : v3(0.75f, 0.7f, 0.62f), band ? L_PAINT : L_WOOD, M_OPAQUE);
        if (j < 3 || j > NA - 4) BR.col = v3_scale(BR.col, 0.85f);
        vec3 p00, p01, p10, p11, n00, n01, n10, n11;
        hull_pt(u0, a0, &p00, &n00); hull_pt(u0, a1, &p01, &n01); hull_pt(u1, a0, &p10, &n10); hull_pt(u1, a1, &p11, &n11);
        float s = 15.0f / 4;
        tri_n(p00, p11, p10, n00, n11, n10, u0 * s, a0, u1 * s, a1, u1 * s, a0);
        tri_n(p00, p01, p11, n00, n01, n11, u0 * s, a0, u0 * s, a1, u1 * s, a1);
    }
    /* transom */
    br_paint(v3(0.7f, 0.66f, 0.58f), L_WOOD, M_OPAQUE);
    for (int j = 0; j < NA; j++) {
        float a0 = -PI / 2 + PI * j / NA, a1 = -PI / 2 + PI * (j + 1) / NA; vec3 p0, p1, nn;
        hull_pt(0, a0, &p0, &nn); hull_pt(0, a1, &p1, &nn);
        vec3 c = v3(0, p0.y * 0.5f + p1.y * 0.5f, p0.z); c.y = 0.2f;
        tri_n(c, p0, p1, v3(0, 0, -1), v3(0, 0, -1), v3(0, 0, -1), 0, 0, p0.x / 3, p0.y / 3, p1.x / 3, p1.y / 3);
    }
    /* deck planking with an open hatch */
    br_paint(v3(0.62f, 0.56f, 0.46f), L_WOOD, M_OPAQUE);
    for (int i = 1; i < NU - 1; i++) {
        float u0 = (float)i / NU, u1 = (float)(i + 1) / NU;
        if (u0 > 0.45f && u0 < 0.58f) continue;
        vec3 a, b, na; hull_pt(u0, -PI / 2, &a, &na); hull_pt(u1, -PI / 2, &b, &na);
        float w0 = fabsf(a.x) * 0.95f, w1 = fabsf(b.x) * 0.95f;
        quad_uv(v3(-w0, a.y - 0.05f, a.z), v3(w0, a.y - 0.05f, a.z), v3(w1, b.y - 0.05f, b.z), v3(-w1, b.y - 0.05f, b.z), 0, a.z / 3, 1.2f, b.z / 3);
    }
    /* wheelhouse */
    br_paint(v3(0.8f, 0.78f, 0.72f), L_PAINT, M_OPAQUE); BR.uvs = 2;
    box(v3(-1.2f, 0.4f, -3.8f), v3(1.2f, 2.5f, -1.2f));
    br_paint(v3(0.55f, 0.35f, 0.25f), L_RUST, M_OPAQUE);
    box(v3(-1.35f, 2.5f, -4.0f), v3(1.35f, 2.75f, -1.0f));
    br_paint(v3(0.1f, 0.12f, 0.12f), L_RUST, M_OPAQUE);
    box(v3(-1.22f, 1.5f, -1.25f), v3(1.22f, 2.2f, -1.18f));
    /* gallows, broken mast, winch */
    br_paint(v3(0.6f, 0.4f, 0.3f), L_RUST, M_OPAQUE);
    tube(v3(0, 0.4f, 1.5f), v3(0, 6.0f, 1.0f), 0.13f, 0.1f, 8, 1);
    tube(v3(0, 4.5f, 1.1f), v3(0.4f, 4.2f, 6.0f), 0.07f, 0.06f, 6, 1);
    tube(v3(-1.6f, 0.3f, -6.2f), v3(-1.6f, 2.6f, -6.3f), 0.08f, 0.08f, 6, 1); tube(v3(-1.6f, 2.6f, -6.3f), v3(1.6f, 2.6f, -6.3f), 0.08f, 0.08f, 6, 1);
    tube(v3(1.6f, 0.3f, -6.2f), v3(1.6f, 2.6f, -6.3f), 0.08f, 0.08f, 6, 1);
    box(v3(-0.7f, 0.3f, -0.6f), v3(0.7f, 1.1f, 0.4f));
    xform_from(first, v3(Z_WRECK.x, ground_h(Z_WRECK.x, Z_WRECK.z) + 1.4f, Z_WRECK.z), 0.6f, 0.42f, -0.05f);
    /* colliders along her length */
    for (int k = -3; k <= 3; k++) {
        float z = k * 2.1f;
        float cy = cosf(0.6f), sy = sinf(0.6f);
        add_coll(v3(Z_WRECK.x + z * sy, ground_h(Z_WRECK.x, Z_WRECK.z) + 0.6f, Z_WRECK.z + z * cy), v3(2.3f, 2.0f, 2.3f));
    }
    /* weed and anemones on her */
    for (int k = 0; k < 30; k++) {
        int i = rnd() % (WM.n - first);
        V *v = &WM.v[first + i];
        if (v->n[1] > 0.5f) weed_card(v3(v->p[0], v->p[1], v->p[2]), frand() < 0.5f ? 3 : 2, frr(0.3f, 0.6f), v3(0.9f, 0.8f, 0.75f));
    }
}

/* ---- above water: lighthouse, keeper's cottage ---- */
static vec3 LIGHT_POS;
static void build_lighthouse(void) {
    float x = 62, z = -118, y = ground_h(x, z) - 0.5f;
    LIGHT_POS = v3(x, y + 18.6f, z);
    br_place(x, y, z, 0, 1);
    const float prof[] = { 2.8f, 0, 2.5f, 6, 2.2f, 12, 2.0f, 16 };
    br_paint(v3(0.95f, 0.94f, 0.9f), L_PAINT, M_OPAQUE);
    lathe(prof, 4, 18, 2);
    const float band[] = { 2.36f, 8.0f, 2.3f, 10.5f };
    br_paint(v3(0.75f, 0.12f, 0.1f), L_PAINT, M_OPAQUE);
    lathe(band, 2, 18, 2);
    br_paint(v3(0.2f, 0.22f, 0.2f), L_RUST, M_OPAQUE);
    const float gal[] = { 2.0f, 16, 2.7f, 16.1f, 2.7f, 16.5f, 1.4f, 16.6f };
    lathe(gal, 4, 18, 1);
    br_paint(v3(1.0f, 0.9f, 0.6f), L_PAINT, M_EMISSIVE); BR.emis = 0.45f;
    const float lamp[] = { 1.4f, 16.6f, 1.4f, 18.6f };
    lathe(lamp, 2, 12, 1);
    br_paint(v3(0.2f, 0.24f, 0.22f), L_RUST, M_OPAQUE);
    const float dome[] = { 1.6f, 18.6f, 1.2f, 19.4f, 0.4f, 19.9f, 0.05f, 20.2f };
    lathe(dome, 4, 12, 1);
    br_reset();
    /* cottage */
    float cx = 52, cz = -122, cy = ground_h(cx, cz) - 0.4f;
    br_place(cx, cy, cz, 0.3f, 1); br_paint(v3(0.93f, 0.92f, 0.88f), L_PAINT, M_OPAQUE); BR.uvs = 3;
    box(v3(-4, 0, -2.5f), v3(4, 3.4f, 2.5f));
    br_paint(v3(0.42f, 0.44f, 0.48f), L_ROCK, M_OPAQUE);
    quad_uv(v3(-4.3f, 3.4f, -2.8f), v3(-4.3f, 3.4f, 2.8f)  , v3(-4.3f, 5.6f, 0), v3(-4.3f, 5.6f, 0), 0, 0, 1, 1);
    quad_uv(v3(-4.3f, 3.3f, 2.8f), v3(4.3f, 3.3f, 2.8f), v3(4.3f, 5.6f, 0), v3(-4.3f, 5.6f, 0), 0, 0, 2, 1);
    quad_uv(v3(4.3f, 3.3f, -2.8f), v3(-4.3f, 3.3f, -2.8f), v3(-4.3f, 5.6f, 0), v3(4.3f, 5.6f, 0), 0, 0, 2, 1);
    br_reset();
}

/* places where the family waits, and the fish homes */
static void build_world(void) {
    RS = 20261215;
    build_terrain();
    WM.n = 0;
    /* boulders: the reef, the kelp forest's rocky floor, the cliff foot, scattered strays */
    struct { const zone *z; int n; float rmin, rmax; } fields[] = { { &Z_REEF, 46, 0.8f, 3.6f }, { &Z_KELP, 30, 0.8f, 2.6f }, { &Z_ARCH, 16, 1.0f, 3.0f }, { &Z_STACK, 8, 1.5f, 3.5f } };
    for (unsigned f = 0; f < sizeof fields / sizeof fields[0]; f++)
        for (int k = 0; k < fields[f].n; k++) {
            float a = frr(0, TAU), r = sqrtf(frand()) * fields[f].z->r * 0.9f;
            float x = fields[f].z->x + cosf(a) * r, z = fields[f].z->z + sinf(a) * r;
            float rx = frr(fields[f].rmin, fields[f].rmax), y = ground_h(x, z);
            rock(v3(x, y + rx * 0.15f, z), rx, rx * frr(0.45f, 0.8f), rx * frr(0.7f, 1.2f), frr(0, TAU), rock_tint(y));
        }
    for (int k = 0; k < 70; k++) {   /* cliff-foot boulders, some breaking the surface */
        float x = frr(-180, 180); if (cove_w(x) > 0.5f) continue;
        float z = coast_z(x) + frr(-1, 12), y = ground_h(x, z), rx = frr(1, 3.2f);
        rock(v3(x, y + rx * 0.2f, z), rx, rx * frr(0.5f, 0.9f), rx * frr(0.7f, 1.2f), frr(0, TAU), rock_tint(y));
    }
    for (int k = 0; k < 40; k++) {
        float x = frr(-170, 170), z = frr(-60, 180), y = ground_h(x, z);
        if (y > -3) continue;
        float rx = frr(0.5f, 1.8f);
        rock(v3(x, y + rx * 0.1f, z), rx, rx * frr(0.4f, 0.7f), rx * frr(0.7f, 1.2f), frr(0, TAU), rock_tint(y));
    }
    /* the sea arch: two legs and a lintel to swim beneath */
    {
        float x = Z_ARCH.x, z = Z_ARCH.z, y = ground_h(x, z);
        rock(v3(x - 6.5f, y + 4, z), 3.4f, 7.5f, 3.6f, 0.2f, rock_tint(y));
        rock(v3(x + 6.5f, y + 4, z + 0.8f), 3.6f, 7.8f, 3.3f, 1.1f, rock_tint(y));
        rock(v3(x, y + 10.5f, z + 0.4f), 9.8f, 2.6f, 3.6f, 0.05f, rock_tint(y + 8));
        nell -= 1;   /* the lintel's sphere would fill the passage: replace with three smaller ones */
        for (int k = -1; k <= 1; k++) add_coll(v3(x + k * 6.0f, y + 10.8f, z + 0.4f), v3(3.6f, 2.2f, 3.4f));
    }
    /* the sea stack: grey tower breaking the surface */
    {
        float x = Z_STACK.x, z = Z_STACK.z, y = ground_h(x, z);
        rock(v3(x, y + 3, z), 6, 6, 5.5f, 0.3f, rock_tint(y));
        rock(v3(x + 0.6f, y + 10, z - 0.3f), 4.6f, 6.5f, 4.2f, 1.0f, rock_tint(0));
        rock(v3(x + 0.2f, y + 16.5f, z + 0.2f), 3.4f, 5, 3.0f, 2.0f, v3(0.9f, 0.88f, 0.84f));
        rock(v3(x - 0.3f, y + 21.0f, z), 2.0f, 2.5f, 2.0f, 0.4f, v3(0.88f, 0.9f, 0.84f));
    }
    /* kelp forest */
    int nk = 0;
    for (int k = 0; k < 6000 && nk < 1450; k++) {
        float a = frr(0, TAU), r = sqrtf(frand()) * Z_KELP.r;
        float x = Z_KELP.x + cosf(a) * r, z = Z_KELP.z + sinf(a) * r, y = ground_h(x, z);
        if (y > -3.0f || frand() > zone_w(&Z_KELP, x, z) + 0.15f) continue;
        float q = frand(); g_detail = q < 0.12f || (q >= 0.5f && frand() < 0.6f); if (q < 0.12f) sugar_kelp(x, z, y - 0.05f); else if (q < 0.5f) tall_kelp(x, z, y - 0.05f); else kelp_plant(x, z, y - 0.05f); g_detail = 0;
        nk++;
    }
    for (int k = 0; k < 160; k++) {   /* outliers at the reef and arch */
        const zone *zz = k < 25 ? &Z_REEF : &Z_ARCH;
        float a = frr(0, TAU), r = sqrtf(frand()) * zz->r;
        float x = zz->x + cosf(a) * r, z = zz->z + sinf(a) * r, y = ground_h(x, z);
        if (y < -16 || y > -3.5f) continue;
        kelp_plant(x, z, y - 0.1f);
    }
    /* seagrass meadow */
    for (int k = 0; k < 1500; k++) {
        float a = frr(0, TAU), r = sqrtf(frand()) * Z_GRASS.r * 1.1f;
        float x = Z_GRASS.x + cosf(a) * r, z = Z_GRASS.z + sinf(a) * r, y = ground_h(x, z);
        if (frand() > zone_w(&Z_GRASS, x, z) * 1.3f || y > -1.2f) continue;
        g_detail = frand() < 0.7f; seagrass_clump(x, z, y); g_detail = 0;
    }
    /* wrack and red weed on the rocks in the shallows */
    for (int k = 0; k < 900; k++) {
        float x = frr(-180, 180), z = frr(-110, 40), y = ground_h(x, z);
        float rk; terrain_eval(x, z, &rk, 0, 0);
        if (y > -0.8f || y < -18 || rk < 0.3f) continue;
        weed_card(v3(x, y - 0.05f, z), y > -5 ? 2 : 3, frr(0.4f, 0.9f), v3(frr(0.8f, 1), frr(0.8f, 1), frr(0.7f, 0.9f)));
    }
    build_wreck();
    build_lighthouse();
    printf("swell: world %d tris (+ terrain %d), %d colliders, %d kelp plants\n", WM.n / 3, ntidx / 3, nell, nk);
}

/* push a point out of the rocks; returns 1 if it moved */
static int collide(vec3 *p, float rad) {
    int hit = 0;
    for (int i = 0; i < nell; i++) {
        ellip *e = &ELL[i];
        vec3 d = v3_sub(*p, e->c);
        vec3 r = v3_add(e->r, v3(rad, rad, rad));
        if (fabsf(d.x) > r.x || fabsf(d.y) > r.y || fabsf(d.z) > r.z) continue;
        vec3 q = v3(d.x / r.x, d.y / r.y, d.z / r.z);
        float l = v3_len(q);
        if (l < 1 && l > 1e-4f) { q = v3_scale(q, 1 / l); *p = v3_add(e->c, v3(q.x * r.x, q.y * r.y, q.z * r.z)); hit = 1; }
    }
    float g = ground_h(p->x, p->z) + rad;
    if (p->y < g) { p->y = g; hit = 1; }
    return hit;
}
