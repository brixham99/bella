/* sw_sound.c - Swell's soundscape, synthesised from engine/audio.c voices: no samples anywhere.
 *   under water : the low pressure-rumble of the sea, snapping-shrimp crackle on the reef, bubble blips,
 *                 your sonar click trains and their echoes, signature whistles from the scattered pod,
 *                 a heartbeat when you are short of air; the whole mix is muffled through a master low-pass
 *   at the surface: the explosive blow and the quick inhale, splashes and breaches, waves washing the shore,
 *                 the wind and herring gulls along the cliffs
 *   music        : soft bell chords when a pod member is found, and a rising peal when the pod is whole */
#include "audio.h"

enum { E_CLICK = 1, E_WHISTLE, E_KIN, E_BLOW, E_SPLASH, E_BREACH, E_REUNION, E_DONE, E_DASH, E_GASP, E_SCATTER };
enum { C_UNDER, C_DEPTH, C_SPEED, C_DANGER, C_PX, C_PY, C_PZ, C_SHORE, C_AT };
static const float KSIG[4][3] = { { 1700, 2600, 7 }, { 1100, 1900, 4.5f }, { 900, 1500, 3 }, { 700, 1250, 2 } };

static mgs_voice *nv(float x, float y, float z) { mgs_voice *v = mgs_voice_new(); v->spatial = 1; v->x = x; v->y = y; v->z = z; return v; }
static mgs_voice *nv2d(void) { mgs_voice *v = mgs_voice_new(); v->spatial = 0; v->pan = 0; return v; }
static void s_noise(float x, float y, float z, float amp, float dur, float f0, float f1, float q, int filt, float att, float d, float rev) {
    mgs_voice *v = nv(x, y, z);
    v->src = MGS_NOISE; v->filt = filt; v->f0 = f0; v->f1 = f1; v->q = q;
    v->dur = dur; v->att = att; v->rel = dur * 0.5f; v->amp = amp; v->delay = d; v->rev = rev;
}
static void s_dust(float x, float y, float z, float amp, float dur, float dens, float f, float q, int filt, float d) {
    mgs_voice *v = nv(x, y, z);
    v->src = MGS_DUST; v->filt = filt; v->f0 = f; v->f1 = f * mgs_arange(0.8f, 1.2f); v->q = q; v->dens = dens;
    v->dur = dur; v->att = 0.01f; v->rel = dur * 0.4f; v->amp = amp; v->delay = d; v->rev = 0.15f;
}
static void s_bell(float f, float amp, float d, float dur) {
    mgs_voice *v = nv2d();
    v->src = MGS_OSC; v->f0 = v->f1 = f; v->fmr = 3.5f; v->fmi = 1.4f; v->fmdecay = 3.0f;
    v->dur = dur; v->att = 0.004f; v->rel = dur * 0.6f; v->decay = 1.4f; v->amp = amp; v->delay = d; v->rev = 0.5f; v->h2 = 0.1f;
    v->pan = mgs_arange(-0.3f, 0.3f);
}
static void s_bubble(float x, float y, float z, float amp, float d) {
    mgs_voice *v = nv(x, y, z);
    float f = mgs_arange(500, 1400);
    v->src = MGS_OSC; v->f0 = f; v->f1 = f * mgs_arange(1.6f, 2.4f); v->curve = 0.5f; v->dur = mgs_arange(0.03f, 0.07f); v->att = 0.002f; v->rel = 0.02f; v->amp = amp; v->delay = d; v->rev = 0.2f;
}
static void s_whistle(float x, float y, float z, float f0, float f1, float vib, float amp, float d, int spatial) {
    /* a dolphin signature whistle: a rising sweep, a wobble, a falling tail */
    for (int seg = 0; seg < 2; seg++) {
        mgs_voice *v = spatial ? nv(x, y, z) : nv2d();
        v->src = MGS_OSC; v->f0 = seg ? f1 : f0; v->f1 = seg ? f0 * 1.2f : f1; v->curve = seg ? 1.4f : 0.7f;
        v->dur = seg ? 0.35f : 0.45f; v->att = 0.03f; v->rel = 0.1f; v->vibf = vib; v->vibd = 0.025f; v->h2 = 0.18f; v->nz = 0.04f;
        v->amp = amp; v->delay = d + (seg ? 0.43f : 0); v->rev = 0.45f;
    }
}
static void s_clicks(float x, float y, float z, float amp, float d, int n) {
    float t = d;
    for (int i = 0; i < n; i++) {
        mgs_voice *v = nv(x, y, z);
        v->src = MGS_NOISE; v->filt = MGS_F_BP; v->f0 = v->f1 = mgs_arange(3500, 5200); v->q = 1.5f;
        v->dur = 0.006f; v->att = 0.0005f; v->rel = 0.004f; v->amp = amp; v->delay = t; v->rev = 0.3f;
        t += 0.05f * (1 - 0.6f * i / n);
    }
}

static float A_t, A_shrimp, A_gull = 4, A_heart, A_bub, A_wash;
static void snd_tick(float dt) {
    A_t += dt;
    float lx, ly, lz; mgs_audio_listener_pos(&lx, &ly, &lz);
    int under = mgs_audio_ctl(C_UNDER) > 0.5f;
    mgs_audio_master_lp(under ? 3200.0f : 20000.0f);
    float px = mgs_audio_ctl(C_PX), py = mgs_audio_ctl(C_PY), pz = mgs_audio_ctl(C_PZ);
    if (under) {
        A_shrimp -= dt;
        if (A_shrimp <= 0) {   /* snapping shrimp crackle from the rocks */
            A_shrimp = mgs_arange(0.3f, 1.2f);
            float a = mgs_arand() * 6.283f, r = mgs_arange(5, 25);
            s_dust(lx + cosf(a) * r, ly - 4, lz + sinf(a) * r, 0.12f, mgs_arange(0.5f, 1.4f), mgs_arange(15, 60), 4500, 0.8f, MGS_F_HP, 0);
        }
        A_bub -= dt * (0.3f + mgs_audio_ctl(C_SPEED) * 0.25f);
        if (A_bub <= 0) { A_bub = mgs_arange(0.4f, 1.6f); s_bubble(px, py + 0.5f, pz, 0.06f, 0); }
    } else {
        A_gull -= dt;
        if (A_gull <= 0) {   /* herring gulls along the cliffs: a laughing call */
            A_gull = mgs_arange(5, 13);
            float gx = lx + mgs_arange(-60, 60), gz = lz - mgs_arange(30, 90), gy = mgs_arange(15, 35);
            int n = 2 + (int)(mgs_arand() * 5); float d = 0;
            for (int i = 0; i < n; i++) {
                mgs_voice *v = nv(gx, gy, gz);
                float f = mgs_arange(1300, 1600) * (i == 0 ? 0.8f : 1);
                v->src = MGS_OSC; v->f0 = f; v->f1 = f * 0.72f; v->dur = i == 0 ? 0.35f : 0.16f; v->att = 0.01f; v->rel = 0.06f; v->nz = 0.5f; v->h2 = 0.5f; v->fmr = 2.01f; v->fmi = 1.2f;
                v->amp = 0.12f; v->delay = d; v->rev = 0.3f; d += i == 0 ? 0.42f : 0.2f;
            }
        }
    }
    float dg = mgs_audio_ctl(C_DANGER);
    if (dg > 0.08f) {   /* heartbeat */
        A_heart -= dt;
        if (A_heart <= 0) {
            A_heart = 60.0f / (62 + dg * 50);
            for (int k = 0; k < 2; k++) {
                mgs_voice *v = nv2d();
                v->src = MGS_OSC; v->f0 = 62; v->f1 = 40; v->dur = 0.16f; v->att = 0.004f; v->rel = 0.1f; v->amp = 0.35f * dg * (k ? 0.7f : 1); v->delay = k * 0.22f; v->rev = 0;
            }
        }
    }
}
static void snd_event(const mgs_aevent *e) {
    switch (e->type) {
    case E_CLICK: s_clicks(e->x, e->y, e->z, 0.35f, 0, 14); s_clicks(e->x, e->y - 4, e->z + 6, 0.08f, 0.45f, 10); break;
    case E_WHISTLE: s_whistle(e->x, e->y, e->z, 2300, 3800, 6, 0.16f, 0, 0); break;
    case E_KIN: { int k = (int)e->a; if (k < 0 || k > 3) k = 0; s_whistle(e->x, e->y, e->z, KSIG[k][0], KSIG[k][1], KSIG[k][2], 0.55f, 0, 1); break; }
    case E_BLOW:
        s_noise(e->x, e->y + 0.3f, e->z, 0.55f, 0.55f, 1400, 500, 0.7f, MGS_F_BP, 0.005f, 0, 0.25f);
        s_noise(e->x, e->y + 0.3f, e->z, 0.3f, 0.35f, 3000, 1500, 0.5f, MGS_F_HP, 0.003f, 0, 0.2f);
        s_noise(e->x, e->y + 0.3f, e->z, 0.18f, 0.4f, 500, 1200, 0.8f, MGS_F_BP, 0.08f, 0.62f, 0.2f);   /* the quick inhale */
        break;
    case E_SPLASH: {
        float s = e->a;
        s_noise(e->x, 0, e->z, 0.5f * s + 0.08f, 0.5f + 0.5f * s, 3500, 500, 0.6f, MGS_F_LP, 0.004f, 0, 0.3f);
        s_dust(e->x, 0, e->z, 0.25f * s + 0.05f, 0.9f * s + 0.2f, 120, 3000, 0.7f, MGS_F_BP, 0.1f);
        for (int i = 0; i < (int)(8 * s) + 2; i++) s_bubble(e->x, -0.5f, e->z, 0.08f, mgs_arange(0, 0.6f));
        break;
    }
    case E_BREACH: s_noise(e->x, e->y, e->z, 0.25f, 0.6f, 600, 2400, 1.2f, MGS_F_BP, 0.05f, 0, 0.2f); break;
    case E_REUNION: {
        int k = (int)e->a; if (k < 0 || k > 3) k = 0;
        static const float ch[4][3] = { { 523.3f, 659.3f, 784.0f }, { 587.3f, 740.0f, 880.0f }, { 493.9f, 622.3f, 740.0f }, { 440.0f, 554.4f, 659.3f } };
        for (int i = 0; i < 3; i++) s_bell(ch[k][i], 0.14f, i * 0.12f, 2.6f);
        s_whistle(e->x, e->y, e->z, KSIG[k][0], KSIG[k][1], KSIG[k][2], 0.4f, 0.3f, 1);
        break;
    }
    case E_DONE: { static const float pe[] = { 523.3f, 659.3f, 784.0f, 1046.5f, 784.0f, 1046.5f, 1318.5f }; for (int i = 0; i < 7; i++) s_bell(pe[i], 0.13f, 1.2f + i * 0.22f, 3.5f); break; }
    case E_DASH: for (int i = 0; i < 10; i++) s_bubble(e->x, e->y, e->z, 0.1f, i * 0.04f); s_noise(e->x, e->y, e->z, 0.15f, 0.5f, 300, 900, 1.0f, MGS_F_BP, 0.02f, 0, 0.2f); break;
    case E_GASP: { mgs_voice *v = nv2d(); v->src = MGS_OSC; v->f0 = 110; v->f1 = 70; v->dur = 0.8f; v->att = 0.05f; v->rel = 0.4f; v->amp = 0.2f; v->nz = 0.3f; break; }
    case E_SCATTER: s_dust(e->x, e->y, e->z, 0.1f, 0.5f, 200, 1800, 0.8f, MGS_F_BP, 0); break;
    }
}
/* beds: the sea's low roar under water; wind and surf wash above */
static float W[2][6]; static uint32_t WR = 0x9E3779B9u; static float B_mix, B_sw;
static void snd_bed(float *l, float *r, int n) {
    int under = mgs_audio_ctl(C_UNDER) > 0.5f;
    float shore = mgs_audio_ctl(C_SHORE);
    B_mix += ((under ? 1.0f : 0.0f) - B_mix) * 0.02f;
    float near = expf(-shore / 40.0f);
    float rumble = 0.06f * B_mix, hiss = 0.006f * B_mix + 0.012f * (1 - B_mix);
    float wind = 0.022f * (1 - B_mix);
    float lc = 1 - expf(-6.2832f * 130 / MGS_SR), mc = 1 - expf(-6.2832f * 700 / MGS_SR), hc = 1 - expf(-6.2832f * 3000 / MGS_SR);
    for (int i = 0; i < n; i++) {
        B_sw += 1.0f / MGS_SR;
        float swell = 0.5f + 0.5f * sinf(B_sw * 0.9f) * sinf(B_sw * 0.37f + 1);
        float wash = (1 - B_mix) * (0.03f + 0.09f * near) * swell * swell;
        for (int c = 0; c < 2; c++) {
            WR ^= WR << 13; WR ^= WR >> 17; WR ^= WR << 5;
            float x = (float)(int32_t)WR * (1.0f / 2147483648.0f);
            float *w = W[c];
            w[0] += (x - w[0]) * lc; w[1] += (w[0] - w[1]) * lc;
            w[2] += (x - w[2]) * mc; w[3] += (w[2] - w[3]) * mc;
            w[4] += (x - w[4]) * hc; w[5] = x - w[4];
            float y = w[1] * 6 * rumble + w[3] * 3 * (wash + wind * 0.5f) + w[5] * hiss + (w[2] - w[3]) * wind;
            if (c) r[i] += y; else l[i] += y;
        }
    }
}
static const mgs_audio_cb SND_CB = { snd_tick, snd_event, snd_bed };

/* ---------------- game thread ---------------- */
static int SND_ON;
static void snd_start(int live) { SND_ON = mgs_audio_init(live, &SND_CB, 0x5E11u); }
static void snd_frame(void) {
    if (!SND_ON) return;
    swimmer *p = &G.P;
    mgs_audio_set_ctl(C_UNDER, G.cam_under ? 1 : 0);
    mgs_audio_set_ctl(C_DEPTH, fmaxf(-G.cam.y, 0));
    mgs_audio_set_ctl(C_SPEED, p->speed);
    mgs_audio_set_ctl(C_DANGER, G.danger);
    mgs_audio_set_ctl(C_PX, p->pos.x); mgs_audio_set_ctl(C_PY, p->pos.y); mgs_audio_set_ctl(C_PZ, p->pos.z);
    mgs_audio_set_ctl(C_SHORE, fmaxf(p->pos.z - coast_z(p->pos.x), 0));
    vec3 f = v3_norm(v3_sub(G.look, G.cam));
    vec3 L = v3_lerp(G.cam, p->pos, 0.5f);
    mgs_audio_listener(L.x, L.y, L.z, f.x, f.y, f.z);
    vec3 q = p->pos;
    if (G.ev_click) mgs_audio_post(E_CLICK, 0, 0, q.x, q.y, q.z);
    if (G.ev_whistle) mgs_audio_post(E_WHISTLE, 0, 0, q.x, q.y, q.z);
    if (G.ev_kin) mgs_audio_post(E_KIN, (float)(G.ev_kin - 1), 0, G.ev_kin_pos.x, G.ev_kin_pos.y, G.ev_kin_pos.z);
    if (G.ev_blow) mgs_audio_post(E_BLOW, 0, 0, q.x, q.y, q.z);
    if (G.ev_splash) mgs_audio_post(E_SPLASH, G.ev_splash_size, 0, q.x, q.y, q.z);
    if (G.ev_breach) mgs_audio_post(E_BREACH, 0, 0, q.x, q.y, q.z);
    if (G.ev_reunion) { vec3 k = G.K[G.ev_reunion - 1].s.pos; mgs_audio_post(E_REUNION, (float)(G.ev_reunion - 1), 0, k.x, k.y, k.z); }
    if (G.ev_done) mgs_audio_post(E_DONE, 0, 0, q.x, q.y, q.z);
    if (G.ev_dash) mgs_audio_post(E_DASH, 0, 0, q.x, q.y, q.z);
    if (G.ev_gasp) mgs_audio_post(E_GASP, 0, 0, q.x, q.y, q.z);
    if (G.ev_scatter == 1) { mgs_audio_post(E_SCATTER, 0, 0, q.x, q.y, q.z); G.ev_scatter = 2; }
}
static void snd_clear(void) {
    G.ev_click = G.ev_whistle = G.ev_kin = G.ev_blow = G.ev_splash = G.ev_breach = G.ev_reunion = G.ev_done = G.ev_dash = G.ev_gasp = 0;
    static float sc; sc += 1.0f / 60; if (sc > 2.5f) { sc = 0; G.ev_scatter = 0; }
}
