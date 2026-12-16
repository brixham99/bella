/* Swell - Modern Game Studio's fifth game: a bottlenose dolphin searching a Cornish-style cove for its scattered pod.
 * Breathe at the surface, click and whistle to find your family, and swim with the fish of the British coast.
 * C on Raspberry Pi OS Lite: EGL + OpenGL ES 3.1 straight onto DRM/KMS through GBM, evdev input, procedural audio.
 * Textures and the font are baked offline by tools/genassets.py and tools/genfont.py into assets/; every mesh,
 * including the flexing dolphins and six fish species, is crafted in code. */
#include "sw_core.h"
#include "gl.h"
#include "input.h"
#include "audio.h"
#include <signal.h>
#include <time.h>
#include <unistd.h>
#include <zlib.h>
#include <libgen.h>
#include "sw_shaders.h"
static double now_s(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec + t.tv_nsec * 1e-9; }

static mat4 m4_ortho(float l, float r, float b, float t, float n, float f) {
    mat4 m = {{0}};
    m.m[0] = 2 / (r - l); m.m[5] = 2 / (t - b); m.m[10] = -2 / (f - n);
    m.m[12] = -(r + l) / (r - l); m.m[13] = -(t + b) / (t - b); m.m[14] = -(f + n) / (f - n); m.m[15] = 1;
    return m;
}
static mat4 m4_inverse(mat4 a) {
    const float *m = a.m; float inv[16]; mat4 r;
    inv[0] = m[5]*m[10]*m[15]-m[5]*m[11]*m[14]-m[9]*m[6]*m[15]+m[9]*m[7]*m[14]+m[13]*m[6]*m[11]-m[13]*m[7]*m[10];
    inv[4] = -m[4]*m[10]*m[15]+m[4]*m[11]*m[14]+m[8]*m[6]*m[15]-m[8]*m[7]*m[14]-m[12]*m[6]*m[11]+m[12]*m[7]*m[10];
    inv[8] = m[4]*m[9]*m[15]-m[4]*m[11]*m[13]-m[8]*m[5]*m[15]+m[8]*m[7]*m[13]+m[12]*m[5]*m[11]-m[12]*m[7]*m[9];
    inv[12] = -m[4]*m[9]*m[14]+m[4]*m[10]*m[13]+m[8]*m[5]*m[14]-m[8]*m[6]*m[13]-m[12]*m[5]*m[10]+m[12]*m[6]*m[9];
    inv[1] = -m[1]*m[10]*m[15]+m[1]*m[11]*m[14]+m[9]*m[2]*m[15]-m[9]*m[3]*m[14]-m[13]*m[2]*m[11]+m[13]*m[3]*m[10];
    inv[5] = m[0]*m[10]*m[15]-m[0]*m[11]*m[14]-m[8]*m[2]*m[15]+m[8]*m[3]*m[14]+m[12]*m[2]*m[11]-m[12]*m[3]*m[10];
    inv[9] = -m[0]*m[9]*m[15]+m[0]*m[11]*m[13]+m[8]*m[1]*m[15]-m[8]*m[3]*m[13]-m[12]*m[1]*m[11]+m[12]*m[3]*m[9];
    inv[13] = m[0]*m[9]*m[14]-m[0]*m[10]*m[13]-m[8]*m[1]*m[14]+m[8]*m[2]*m[13]+m[12]*m[1]*m[10]-m[12]*m[2]*m[9];
    inv[2] = m[1]*m[6]*m[15]-m[1]*m[7]*m[14]-m[5]*m[2]*m[15]+m[5]*m[3]*m[14]+m[13]*m[2]*m[7]-m[13]*m[3]*m[6];
    inv[6] = -m[0]*m[6]*m[15]+m[0]*m[7]*m[14]+m[4]*m[2]*m[15]-m[4]*m[3]*m[14]-m[12]*m[2]*m[7]+m[12]*m[3]*m[6];
    inv[10] = m[0]*m[5]*m[15]-m[0]*m[7]*m[13]-m[4]*m[1]*m[15]+m[4]*m[3]*m[13]+m[12]*m[1]*m[7]-m[12]*m[3]*m[5];
    inv[14] = -m[0]*m[5]*m[14]+m[0]*m[6]*m[13]+m[4]*m[1]*m[14]-m[4]*m[2]*m[13]-m[12]*m[1]*m[6]+m[12]*m[2]*m[5];
    inv[3] = -m[1]*m[6]*m[11]+m[1]*m[7]*m[10]+m[5]*m[2]*m[11]-m[5]*m[3]*m[10]-m[9]*m[2]*m[7]+m[9]*m[3]*m[6];
    inv[7] = m[0]*m[6]*m[11]-m[0]*m[7]*m[10]-m[4]*m[2]*m[11]+m[4]*m[3]*m[10]+m[8]*m[2]*m[7]-m[8]*m[3]*m[6];
    inv[11] = -m[0]*m[5]*m[11]+m[0]*m[7]*m[9]+m[4]*m[1]*m[11]-m[4]*m[3]*m[9]-m[8]*m[1]*m[7]+m[8]*m[3]*m[5];
    inv[15] = m[0]*m[5]*m[10]-m[0]*m[6]*m[9]-m[4]*m[1]*m[10]+m[4]*m[2]*m[9]+m[8]*m[1]*m[6]-m[8]*m[2]*m[5];
    float det = m[0] * inv[0] + m[1] * inv[4] + m[2] * inv[8] + m[3] * inv[12];
    det = det != 0 ? 1.0f / det : 0;
    for (int i = 0; i < 16; i++) r.m[i] = inv[i] * det;
    return r;
}


#include "sw_world.c"
#include "sw_creatures.c"
#include "sw_game.c"
#include "sw_render.c"
#include "sw_frame.c"
#include "sw_sound.c"

/* ---------------------------------------------------------------- screenshot scenes */
static double g_upd_ms;
static void place(float x, float y, float z, float yaw, float pitch) {
    G.P.pos = v3(x, y, z); G.P.yaw = yaw; G.P.pitch = pitch;
}
static void kin_to_slots(void) {
    dpose pp = sw_pose(&G.P);
    for (int k = 0; k < NKIN; k++) {
        kin *q = &G.K[k]; vec3 sl = q->slot;
        q->s.pos = v3_add(pp.pos, v3_add(v3_scale(pp.right, sl.x), v3_add(v3(0, sl.y, 0), v3_scale(pp.fwd, -sl.z))));
        q->s.yaw = G.P.yaw; q->s.pitch = G.P.pitch * 0.5f; q->s.speed = 1.8f; q->s.phase = k * 1.7f;
    }
}
static void apply_scene(int s) {
    G.scene = s; G.title = 0; G.msg_t = 0; G.hold = 1; G.sc_cam = 1;
    float sy = -0.45f;   /* toward the sun */
    switch (s) {
    case 1: place(68, -6.5f, -6, 1.9f, 0.05f); G.scy = 1.9f + 1.25f; G.scp = 0.2f; G.scd = 2.5f; break;                    /* hero, on the reef */
    case 2: {   /* the dim deep: a herring shoal at 20 m, Mara further down in the blue */
            place(14, -20, 108, 0.3f, -0.12f); G.scy = 0.3f + 1.3f; G.scp = 0.1f; G.scd = 4.5f;
            G.K[K_MARA].s.pos = v3(17, -24.5f, 114);
            for (int si = 0; si < G.ns; si++) if (G.S[si].sp == SP_HERRING) {
                vec3 b2 = v3(sinf(G.scy) * cosf(G.scp), sinf(G.scp), cosf(G.scy) * cosf(G.scp));
                vec3 h = v3_add(G.P.pos, v3_scale(b2, -3.5f)); h.y += 0.8f;
                G.S[si].home = G.S[si].goal = h; G.S[si].rad = 4; G.S[si].t = 99;
                for (int i = 0; i < G.S[si].n; i++) { fish *f = &G.F[G.S[si].first + i]; f->p = v3(h.x + frr(-4, 4), h.y + frr(-1.5f, 1.5f), h.z + frr(-4, 4)); f->v = v3(1.2f, 0, -0.5f); }
                break;
            }
            break; }
    case 3: place(20, -2.4f, -36, 0.6f, 0.1f); G.scy = 0.6f + 0.4f; G.scp = -1.05f; G.scd = 6.0f; break;                    /* looking up at Snell's window */
    case 4: place(40, -0.12f, -60, 0.25f + PI * 0.5f, 0.0f); G.scy = 0.25f + 0.0f; G.scp = 0.035f; G.scd = 4.2f; break;             /* half in, half out, toward the cliffs */
    case 5: {   /* a mackerel school streaming past, the dolphin behind */
            place(22, -6, -28, 0.4f, 0); G.scy = 0.4f + PI * 0.5f + 0.3f; G.scp = 0.08f; G.scd = 7.5f;
            vec3 b2 = v3(sinf(G.scy) * cosf(G.scp), sinf(G.scp), cosf(G.scy) * cosf(G.scp));
            vec3 h = v3_add(v3_add(G.P.pos, v3(0, 0.25f, 0)), v3_scale(b2, 4.2f));
            float hy = G.scy + PI * 0.5f;
            G.S[0].home = G.S[0].goal = v3_add(h, v3(sinf(hy) * 6, 0, cosf(hy) * 6)); G.S[0].rad = 1; G.S[0].t = 99; G.S[0].spd = 1.6f;
            for (int i = 0; i < G.S[0].n; i++) { fish *f = &G.F[G.S[0].first + i]; f->p = v3(h.x + frr(-2.2f, 2.2f) - sinf(hy) * 1.5f, h.y + frr(-0.9f, 0.9f), h.z + frr(-2.2f, 2.2f) - cosf(hy) * 1.5f); f->v = v3(sinf(hy) * 1.6f, 0, cosf(hy) * 1.6f); }
            break; }
    case 6: place(-30, -5.0f, -38, 0.9f, 0.05f); for (int k = 0; k < NKIN; k++) G.K[k].found = 1; G.found = NKIN; G.all_found = 1; G.done_t = 30;   /* the pod together over the kelp */
            kin_to_slots(); G.scy = 0.9f + 2.2f; G.scp = 0.12f; G.scd = 7.0f; break;
    case 7: place(112, -0.12f, -46, -0.3f + PI * 0.5f, 0.0f); G.hold = 1; G.scy = 0.4f - 0.7f; G.scp = 0.1f; G.scd = 5.5f; break;      /* the sea stack from the surface */
    case 8: place(-60, -6, -44, sy, 0.1f); G.scy = sy - 1.35f; G.scp = -0.25f; G.scd = 5.0f; break;                   /* kelp forest and god rays */
    case 9: {   /* the wreck, its resident pollack shoal drifting between us and the hull */
            place(-17, -14, 55, -0.9f, -0.1f); G.scy = -0.9f + PI - 0.4f; G.scp = 0.12f; G.scd = 5.0f;
            vec3 b2 = v3(sinf(G.scy) * cosf(G.scp), sinf(G.scp), cosf(G.scy) * cosf(G.scp));
            vec3 h = v3_add(G.P.pos, v3_scale(b2, -2.0f));
            for (int si = 0; si < G.ns; si++) if (G.S[si].sp == SP_POLLACK) {
                G.S[si].home = G.S[si].goal = h; G.S[si].rad = 2; G.S[si].t = 99; G.S[si].ymin = h.y - 1.2f; G.S[si].ymax = h.y + 1.2f;
                for (int i = 0; i < G.S[si].n; i++) { fish *f = &G.F[G.S[si].first + i]; f->p = v3(h.x + frr(-1.8f, 1.8f), h.y + frr(-0.7f, 0.7f), h.z + frr(-1.8f, 1.8f)); f->v = v3(0.6f, 0, 0.3f); }
                break;
            }
            break; }                 /* the wreck */
    }
    G.cam_init = 0;
}

static uint8_t *read_frame(void) {
    static uint8_t *rgba, *rgb;
    if (!rgba) { rgba = malloc((size_t)R.iw * R.ih * 4); rgb = malloc((size_t)R.iw * R.ih * 3); }
    glBindFramebuffer(GL_READ_FRAMEBUFFER, R.fboLdr);
    glReadPixels(0, 0, R.iw, R.ih, GL_RGBA, GL_UNSIGNED_BYTE, rgba);
    for (int y = 0; y < R.ih; y++) {
        const uint8_t *s = rgba + (size_t)(R.ih - 1 - y) * R.iw * 4; uint8_t *d = rgb + (size_t)y * R.iw * 3;
        for (int x = 0; x < R.iw; x++) { d[0] = s[0]; d[1] = s[1]; d[2] = s[2]; d += 3; s += 4; }
    }
    return rgb;
}
static int save_ppm(const char *path) {
    uint8_t *rgb = read_frame(); FILE *f = fopen(path, "wb"); if (!f) { perror(path); return -1; }
    fprintf(f, "P6\n%d %d\n255\n", R.iw, R.ih); fwrite(rgb, 3, (size_t)R.iw * R.ih, f); fclose(f); return 0;
}
static void present(mgs_gl *g) {
    glBindFramebuffer(GL_READ_FRAMEBUFFER, R.fboLdr);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, mgs_gl_target(g));
    glViewport(0, 0, g->w, g->h);
    if (R.iw != g->w || R.ih != g->h) { glClearColor(0, 0, 0, 1); glClear(GL_COLOR_BUFFER_BIT); }
    float s = fminf((float)g->w / R.iw, (float)g->h / R.ih); int dw = (int)(R.iw * s), dh = (int)(R.ih * s), ox = (g->w - dw) / 2, oy = (g->h - dh) / 2;
    glBlitFramebuffer(0, 0, R.iw, R.ih, ox, oy + dh, ox + dw, oy, GL_COLOR_BUFFER_BIT, (dw == R.iw) ? GL_NEAREST : GL_LINEAR);
    mgs_gl_swap(g);
}

static volatile sig_atomic_t g_quit;
static void on_quit(int s) { (void)s; g_quit = 1; }
static void on_crash(int s) { mgs_gl_emergency(); signal(s, SIG_DFL); raise(s); }


int main(int argc, char **argv) {
    int headless = 0, bench = 0, shot_frame = 120, burst = 1; double seconds = 0; const char *shot = 0;
    for (int i = 1; i < argc; i++) {
        const char *a = argv[i], *v = i + 1 < argc ? argv[i + 1] : 0;
        if (!strcmp(a, "--headless")) headless = 1;
        else if (!strcmp(a, "--seconds") && v) { seconds = atof(v); i++; }
        else if (!strcmp(a, "--shot") && v) { shot = v; i++; }
        else if (!strcmp(a, "--shot-frame") && v) { shot_frame = atoi(v); i++; }
        else if (!strcmp(a, "--burst") && v) { burst = atoi(v); i++; }
        else if (!strcmp(a, "--bench")) bench = 1;
        else if (!strcmp(a, "--assets") && v) { snprintf(g_asset_dir, sizeof g_asset_dir, "%s", v); i++; }
        else if (!strcmp(a, "--help") || !strcmp(a, "-h")) {
            printf("usage: %s [--headless] [--seconds S] [--shot out.ppm|DIR] [--shot-frame N] [--burst K] [--bench] [--assets DIR]\n"
                   "env: MGS_RES=WxH (default 960x540), SW_SCENE=1..9, SW_NOHUD=1, SW_INVERT=1, SW_FPS=30, MGS_VOLUME, MGS_MUTE\n", argv[0]);
            return 0;
        }
    }
    if (!strcmp(g_asset_dir, "assets")) {
        char exe[512]; ssize_t n = readlink("/proc/self/exe", exe, sizeof exe - 1);
        if (n > 0) { exe[n] = 0; char *d = dirname(exe); snprintf(g_asset_dir, sizeof g_asset_dir, "%s/../assets", d); }
    }
    signal(SIGINT, on_quit); signal(SIGTERM, on_quit); signal(SIGHUP, on_quit);
    signal(SIGSEGV, on_crash); signal(SIGABRT, on_crash); signal(SIGFPE, on_crash);
    setvbuf(stdout, 0, _IOLBF, 0);
    if (!getenv("MGS_FILTER")) setenv("MGS_FILTER", "default", 0);
    mgs_gl_set_default_res(960, 540);
    int ew = 960, eh = 540; mgs_gl_env_res(&ew, &eh);
    mgs_gl g;
    if (mgs_gl_open(&g, headless, eh)) return 1;
    int iw = ew, ih = eh;
    g_nohud = getenv("SW_NOHUD") && atoi(getenv("SW_NOHUD"));

    double t0 = now_s();
    DCOL_CAPE = rgb(46, 50, 56); DCOL_FLANK = rgb(132, 135, 138); DCOL_BELLY = rgb(240, 236, 234);
    BR.m = &WM;
    build_world();
    game_init();
    if (getenv("SW_SCENE")) apply_scene(atoi(getenv("SW_SCENE")));
    if (getenv("SW_SIM")) {   /* fast headless simulation of the demo autopilot, for testing the game loop */
        double secs = atof(getenv("SW_SIM")); mgs_input z; memset(&z, 0, sizeof z);
        int surf = 0, forced = 0, breaches = 0, was_air = 0; float minb = 1;
        if (getenv("SW_SIM_DEEP")) { G.P.pos.y = -15; G.breath = 0.03f; }
        for (long i = 0; i < (long)(secs * 60); i++) {
            game_update(&z, 1.0f / 60); 
            if (G.ev_blow) surf++; if (G.forced && !forced) forced = 1; if (G.airborne && !was_air) breaches++; was_air = G.airborne;
            if (G.breath < minb) minb = G.breath;
            snd_clear();
            if (i % (getenv("SW_SIM_DEEP") ? 60 : 600) == 0) printf("t=%5.0f pos %6.1f %6.1f %6.1f breath %3.0f%% pod %d surface %d air %d forced %d msg '%s'\n", G.t, G.P.pos.x, G.P.pos.y, G.P.pos.z, G.breath * 100, G.found, G.at_surface, G.airborne, (int)G.forced, G.msg_t > 0 ? G.msg2 : "");
        }
        if (getenv("SW_DUMPF")) { int sp = atoi(getenv("SW_DUMPF")); for (int i = 0; i < G.nf; i++) if (G.F[i].sp == sp) printf("fish %d sch %d at %.1f %.1f %.1f\n", i, G.F[i].school, G.F[i].p.x, G.F[i].p.y, G.F[i].p.z); printf("player %.1f %.1f %.1f cam %.1f %.1f %.1f ns %d nf %d\n", G.P.pos.x, G.P.pos.y, G.P.pos.z, G.cam.x, G.cam.y, G.cam.z, G.ns, G.nf); }
        printf("sim: %.0f s, pod %d/4, blows %d, breaches %d, min breath %.0f%%, ever forced %d\n", secs, G.found, surf, breaches, minb * 100, forced);
        return 0;
    }
    gpu_init(iw, ih);
    if (load_textures()) return 1;
    upload_world();
    printf("swell: %dx%d -> %dx%d, built in %.2f s. Left stick swim, RT faster, B dash, A sonar, X/Y whistle, RB camera, Start mute, Back quits\n",
           iw, ih, headless ? iw : g.w, headless ? ih : g.h, now_s() - t0);

    mgs_input in; memset(&in, 0, sizeof in);
    if (!headless) mgs_input_init(&in);
    snd_start(!headless && !G.scene);
    printf("swell: procedural sound %s (Start toggles mute; MGS_VOLUME=0..4, MGS_MUTE=1)\n", SND_ON ? "on" : "off");
    const double DT = 1.0 / 60.0;
    { long sk = mgs_env_int("MGS_SKIP", 0); mgs_input z; memset(&z, 0, sizeof z); for (long i = 0; i < sk; i++) { game_update(&z, (float)DT); snd_clear(); } }
    int fps_cap = (int)mgs_env_int("SW_FPS", 30); double pace = 0;
    double start = now_s(), prev = start, acc = 0, stat_t = start, rsum = 0, rmax = 0;
    long frame = 0, sframes = 0, glerr = 0, tri_sum = 0;
    while (!g_quit && !in.quit) {
        if (!headless && fps_cap > 0 && fps_cap < 60) {
            double want = pace + 1.0 / fps_cap - 0.006, tn;
            while ((tn = now_s()) < want) { double d = want - tn; struct timespec ts = { 0, (long)(d * 1e9 * 0.9) }; nanosleep(&ts, 0); }
            pace = (tn - pace > 0.1) ? tn : pace + 1.0 / fps_cap; if (pace > tn + 0.01) pace = tn;
        }
        double now = now_s();
        if (!headless && frame > 30) {   /* dynamic resolution: drop the scene scale on missed frames, creep back when steady */
            static double hold_until, calm_since; static float ceiling = 1.0f; static unsigned miss_bits;
            double fd = now - prev;
            int miss = fd > 1.0 / fps_cap + 0.008;
            miss_bits = (miss_bits << 1) | (unsigned)miss;
            int recent = __builtin_popcount(miss_bits & 0x3fffffffu);   /* misses in the last 30 frames */
            if (recent >= 2 && g_rscale > 0.66f) { ceiling = g_rscale; g_rscale = fmaxf(g_rscale - 0.1f, 0.66f); miss_bits = 0; hold_until = now + 10; calm_since = now; }
            if (miss) calm_since = now;
            if (now - calm_since > 2.0 && g_rscale < 1.0f) {
                float lim = now < hold_until ? ceiling - 0.05f : 1.0f;
                if (g_rscale < lim) { g_rscale = fminf(g_rscale + 0.04f, lim); calm_since = now; }
            }
        }
        if (headless && getenv("SW_RS")) g_rscale = (float)atof(getenv("SW_RS"));
        if (headless) acc += DT; else { double d = now - prev; acc += d > 0.25 ? 0.25 : d; }
        prev = now;
        if (!headless) mgs_input_poll(&in, now);
        int stepped = 0;
        double u0 = now_s();
        while (acc >= DT) { game_update(&in, (float)DT); snd_frame(); snd_clear(); acc -= DT; stepped = 1; g_mute_t -= (float)DT; }
        g_upd_ms += (now_s() - u0) * 1000;
        if (in.pressed & MGS_START) { mgs_audio_toggle_mute(); g_mute_t = 2; }
        if (stepped) mgs_input_clear_pressed(&in);
        double r0 = now_s();
        gl_render(); mgs_gl_mark(5);
        if (bench) glFinish();
        double rms = (now_s() - r0) * 1000; rsum += rms; if (rms > rmax) rmax = rms; tri_sum += R.tris;
        if (shot) {
            size_t len = strlen(shot); int ppm = len > 4 && !strcmp(shot + len - 4, ".ppm");
            if (ppm ? frame == shot_frame : (frame >= shot_frame && frame < shot_frame + burst)) {
                char path[512];
                if (ppm) snprintf(path, sizeof path, "%s", shot); else snprintf(path, sizeof path, "%s/frame_%05ld.ppm", shot, frame);
                if (save_ppm(path) == 0) printf("screenshot: %s (frame %ld, %dx%d)\n", path, frame, iw, ih);
                if (ppm && seconds <= 0) g_quit = 1;
            }
        }
        if (!headless) present(&g);
        mgs_gl_tick();
        for (GLenum e; (e = glGetError()) != GL_NO_ERROR;) { if (glerr < 5) fprintf(stderr, "swell: GL error 0x%x\n", e); glerr++; }
        frame++; sframes++;
        double t = now_s();
        if (t - stat_t >= 2.0) {
            printf("swell: %.1f fps, update %.2f ms, cpu+submit %.2f ms avg / %.2f max, %ld tris, %d draws, breath %.0f%%, pod %d/4, depth %.1f m, pad %s\n",
                   sframes / (t - stat_t), g_upd_ms / sframes, rsum / sframes, rmax, tri_sum / sframes, R.draws, G.breath * 100, G.found, -G.P.pos.y, in.pad_connected ? in.pad_name : "none (demo autopilot)");
            if (!headless) { printf("  (vsync wait %.2f ms, scene scale %.2f)\n", g.wait_ms / sframes, g_rscale); g.wait_ms = 0; }
            stat_t = t; g_upd_ms = 0; sframes = 0; rsum = rmax = 0; tri_sum = 0;
        }
        double elapsed = headless ? frame * DT : t - start;
        if (seconds > 0 && elapsed >= seconds) break;
    }
    double wall = now_s() - start;
    printf("swell: %ld frames in %.1f s (%.1f fps), %ld GL errors, pod %d/4\n", frame, wall, frame / wall, glerr, G.found);
    if (SND_ON) mgs_audio_close();
    if (!headless) mgs_input_close(&in);
    mgs_gl_flipstats(); mgs_gl_close(&g);
    return 0;
}
