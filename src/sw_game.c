/* sw_game.c - swimming, breathing, the lost pod, fish schools, the camera and the demo autopilot. */

typedef struct {
    vec3 pos; float yaw, pitch, roll;
    float speed, phase, amp, turn, flip, beat;   /* beat: fluke-beat frequency (Hz) */
    float len, calf;
} swimmer;
static vec3 sw_fwd(const swimmer *s) { return v3(sinf(s->yaw) * cosf(s->pitch), sinf(s->pitch), cosf(s->yaw) * cosf(s->pitch)); }
static dpose sw_pose(const swimmer *s) {
    dpose p; p.pos = s->pos; p.fwd = sw_fwd(s);
    vec3 r = v3_norm(v3_cross(p.fwd, v3(0, 1, 0))), u = v3_cross(r, p.fwd);
    float cr = cosf(s->roll), sr = sinf(s->roll);
    p.right = v3_add(v3_scale(r, cr), v3_scale(u, sr)); p.up = v3_add(v3_scale(u, cr), v3_scale(r, -sr));
    p.len = s->len; p.phase = s->phase; p.amp = s->amp; p.turn = s->turn; p.flip = s->flip; p.calf = s->calf;
    return p;
}

enum { K_PIP, K_FINN, K_WREN, K_MARA, NKIN };
typedef struct {
    swimmer s; const char *name, *who; int found; vec3 home; float orbit, orbit_r, call_t, depth;
    float sig0, sig1, sigv;   /* signature whistle */
    vec3 slot;                /* formation offset once reunited (right, up, back) */
    float seen;               /* sonar highlight */
} kin;

typedef struct { vec3 p, v; float phase, var, len, cool; int sp, school; } fish;
typedef struct { int sp, first, n; vec3 home, goal; float rad, ymin, ymax, spd, tight, flee, t; } school;
#define MAXF 900
#define MAXS 160

typedef struct { vec3 p, v; float life, max, size; int kind; } part;   /* kind: 0 bubble, 1 spray, 2 splash drop, 3 blow mist */
#define MAXPART 2500

static struct {
    float t; int scene, hold;
    swimmer P; vec3 vel; int airborne, at_surface, was_under; float breath, danger, surf_t, under_t, dash, dash_cool, forced;
    float sonar_t, sonar_r; float whistle_t; int answer; float answer_t;
    vec3 cam, look; float cyaw, cpitch, cdist, oyaw, opitch; int cam_init, cam_far, cam_under, cam_under_prev; float cam_surf_t;
    float scy, scp, scd; int sc_cam;
    kin K[NKIN]; int found, all_found; float done_t;
    fish F[MAXF]; int nf; school S[MAXS]; int ns;
    part PA[MAXPART]; int npa;
    char msg[96], msg2[96]; float msg_t; float title; float flash;
    /* events for the sound */
    int ev_click, ev_whistle, ev_kin, ev_blow, ev_splash, ev_breach, ev_reunion, ev_done, ev_dash, ev_gasp, ev_scatter;
    vec3 ev_kin_pos; float ev_splash_size;
    int demo, demo_leg; float demo_t;
    float sun_t;
} G;

static void say(const char *a, const char *b, float t) { snprintf(G.msg, sizeof G.msg, "%s", a); snprintf(G.msg2, sizeof G.msg2, "%s", b ? b : ""); G.msg_t = t; }

static vec3 kin_home(int k) {
    switch (k) {
    case K_PIP:  return v3(Z_KELP.x + 6, 0, Z_KELP.z + 4);
    case K_FINN: return v3(Z_REEF.x - 4, 0, Z_REEF.z + 2);
    case K_WREN: return v3(Z_WRECK.x + 3, 0, Z_WRECK.z - 6);
    default:     return v3(Z_DEEP.x - 4, 0, Z_DEEP.z - 12);
    }
}
static void add_school(int sp, int n, vec3 home, float rad, float ymin, float ymax, float spd, float tight, float len) {
    if (G.ns >= MAXS) return;
    school *s = &G.S[G.ns++]; s->sp = sp; s->first = G.nf; s->home = s->goal = home; s->rad = rad; s->ymin = ymin; s->ymax = ymax; s->spd = spd; s->tight = tight; s->flee = 0; s->t = frr(0, 10);
    for (int i = 0; i < n && G.nf < MAXF; i++) {
        fish *f = &G.F[G.nf++];
        float a = frr(0, TAU), r = frr(0, 1) * (n > 1 ? 3 + n * 0.04f : 0.5f);
        f->p = v3(home.x + cosf(a) * r, 0, home.z + sinf(a) * r);
        float g = ground_h(f->p.x, f->p.z);
        f->p.y = clampf(lerpf(ymin, ymax, frand()), g + 0.6f, -0.8f);
        float h = frr(0, TAU); f->v = v3(sinf(h) * spd, 0, cosf(h) * spd);
        f->phase = frr(0, TAU); f->var = frand(); f->len = len * frr(0.85f, 1.15f); f->sp = sp; f->school = G.ns - 1; f->cool = 0;
    }
    s->n = G.nf - s->first;
}
static void kin_init(void) {
    static const char *names[NKIN] = { "Pip", "Finn", "Wren", "Mara" };
    static const char *who[NKIN] = { "your little sister", "your brother", "your aunt", "your mother" };
    static const float s0[NKIN] = { 1700, 1100, 900, 700 }, s1[NKIN] = { 2600, 1900, 1500, 1250 }, sv[NKIN] = { 7, 4.5f, 3, 2 };
    static const float lens[NKIN] = { 1.45f, 2.3f, 2.6f, 2.8f };
    for (int k = 0; k < NKIN; k++) {
        kin *q = &G.K[k]; memset(q, 0, sizeof *q);
        q->name = names[k]; q->who = who[k]; q->home = kin_home(k);
        float g = ground_h(q->home.x, q->home.z);
        q->depth = k == K_MARA ? g + 6 : fminf(g + 2.5f, -2.0f);
        q->home.y = q->depth;
        q->s.pos = q->home; q->s.len = lens[k]; q->s.calf = k == K_PIP ? 1 : 0; q->s.beat = 1.0f; q->s.amp = 0.05f;
        q->orbit = frr(0, TAU); q->orbit_r = k == K_PIP ? 3.5f : 6; q->call_t = 4 + k * 2.5f;
        q->sig0 = s0[k]; q->sig1 = s1[k]; q->sigv = sv[k];
    }
    G.K[K_PIP].slot = v3(1.6f, -0.6f, 0.4f); G.K[K_FINN].slot = v3(-3.0f, 0.4f, 2.8f);
    G.K[K_WREN].slot = v3(3.4f, 0.6f, 3.6f); G.K[K_MARA].slot = v3(-1.8f, -0.9f, 0.8f);
}
static void game_init(void) {
    memset(&G, 0, sizeof G);
    RS = 4242;
    G.P.pos = v3(12, -3, -42); G.P.yaw = PI * 0.95f; G.P.len = 2.6f; G.P.beat = 1.2f; G.P.amp = 0.06f;
    G.breath = 1; G.cdist = 5.5f; G.cam_surf_t = 10; G.title = 8; G.was_under = 1;
    kin_init();
    /* fish of the cove */
    add_school(SP_MACKEREL, 90, v3(22, 0, -28), 26, -9, -3, 2.2f, 2.2f, 0.36f);
    add_school(SP_MACKEREL, 70, v3(95, 0, 45), 30, -14, -5, 2.2f, 2.2f, 0.34f);
    add_school(SP_HERRING, 150, v3(14, 0, 112), 26, -26, -10, 1.8f, 2.5f, 0.27f);
    add_school(SP_BASS, 9, v3(Z_GRASS.x, 0, Z_GRASS.z), 16, -5, -2, 1.3f, 0.6f, 0.62f);
    add_school(SP_BASS, 8, v3(Z_REEF.x - 8, 0, Z_REEF.z - 6), 16, -12, -4, 1.3f, 0.6f, 0.66f);
    add_school(SP_BASS, 10, v3(-8, 0, -80), 18, -4, -1.5f, 1.4f, 0.6f, 0.58f);
    add_school(SP_POLLACK, 24, v3(Z_WRECK.x, 0, Z_WRECK.z), 12, -18, -10, 1.0f, 0.9f, 0.72f);
    add_school(SP_BASS, 10, v3(4, 0, -50), 14, -6, -2, 1.3f, 0.7f, 0.6f);   /* bass near the start */
    add_school(SP_POLLACK, 14, v3(-40, 0, -36), 12, -10, -4, 1.0f, 0.7f, 0.65f);
    for (int k = 0; k < 30; k++) {
        const zone *z = k < 18 ? &Z_REEF : &Z_KELP;
        float a = frr(0, TAU), r = frr(2, z->r * 0.7f);
        vec3 h = v3(z->x + cosf(a) * r, 0, z->z + sinf(a) * r); float g = ground_h(h.x, h.z);
        add_school(SP_CUCKOO, 1, h, 3, g + 0.6f, g + 2.0f, 0.5f, 0, 0.32f);
    }
    for (int k = 0; k < 30; k++) {
        const zone *z = k < 16 ? &Z_KELP : &Z_REEF;
        float a = frr(0, TAU), r = frr(2, z->r * 0.7f);
        vec3 h = v3(z->x + cosf(a) * r, 0, z->z + sinf(a) * r); float g = ground_h(h.x, h.z);
        add_school(SP_BALLAN, 1, h, 3, g + 0.6f, g + 2.5f, 0.45f, 0, 0.42f);
    }
    for (int k = 0; k < 45; k++) {
        vec3 h = v3(frr(-40, 70), 0, frr(85, 170));
        float g = ground_h(h.x, h.z);
        add_school(SP_JELLY, 1, h, 6, fmaxf(g + 3, -26), -2.5f, 0.12f, 0, frr(0.18f, 0.32f));
    }
    say("Swell", "Your pod is scattered across the cove. Listen for their whistles.", 7);
}

/* ---------------------------------------------------------------- particles */
static void spawn(vec3 p, vec3 v, float life, float size, int kind) {
    if (G.npa >= MAXPART) return;
    part *q = &G.PA[G.npa++]; q->p = p; q->v = v; q->life = q->max = life; q->size = size; q->kind = kind;
}
static void blow_fx(vec3 bh) {
    for (int i = 0; i < 160; i++) {
        float a = frr(0, TAU), r = frr(0, 0.6f), up = frr(3.5f, 7.5f);
        spawn(bh, v3(cosf(a) * r + frr(-0.3f, 0.3f), up, sinf(a) * r), frr(0.6f, 1.6f), frr(0.03f, 0.1f), i < 60 ? 3 : 1);
    }
}
static void splash_fx(vec3 p, float size) {
    int n = (int)(120 * size);
    for (int i = 0; i < n; i++) {
        float a = frr(0, TAU), r = frr(0.8f, 3.0f) * size, up = frr(1.5f, 5.5f) * sqrtf(size);
        spawn(v3(p.x + cosf(a) * 0.3f, 0.05f, p.z + sinf(a) * 0.3f), v3(cosf(a) * r, up, sinf(a) * r), frr(0.5f, 1.3f), frr(0.03f, 0.08f), 2);
    }
    for (int i = 0; i < n; i++) spawn(v3(p.x + frr(-1, 1) * size, frr(-1.5f, -0.1f), p.z + frr(-1, 1) * size), v3(frr(-0.3f, 0.3f), frr(0.2f, 1.2f), frr(-0.3f, 0.3f)), frr(1.0f, 3.0f), frr(0.02f, 0.06f), 0);
}
static void parts_update(float dt) {
    for (int i = 0; i < G.npa;) {
        part *q = &G.PA[i];
        q->life -= dt;
        float sh = wave_h(q->p.x, q->p.z, G.t);
        if (q->kind == 0) {   /* bubbles wobble up and burst at the surface */
            q->v.y += 2.0f * dt; if (q->v.y > 1.6f) q->v.y = 1.6f;
            q->p.x += sinf(q->life * 9 + i) * 0.3f * dt; q->p.z += cosf(q->life * 7 + i) * 0.3f * dt;
            if (q->p.y > sh - 0.05f) q->life = 0;
        } else {
            q->v.y -= (q->kind == 3 ? 3.5f : 9.8f) * dt;
            float drag = q->kind == 3 ? 2.0f : 0.3f;
            q->v = v3_scale(q->v, 1 - drag * dt);
            if (q->kind == 3) q->size += dt * 0.25f;
            if (q->p.y < sh && q->v.y < 0) q->life = 0;
        }
        q->p = v3_add(q->p, v3_scale(q->v, dt));
        if (q->life <= 0) { G.PA[i] = G.PA[--G.npa]; continue; }
        i++;
    }
}

/* ---------------------------------------------------------------- fish */
static void fish_update(float dt) {
    vec3 dol[1 + NKIN]; int nd = 0; dol[nd++] = G.P.pos;
    for (int k = 0; k < NKIN; k++) dol[nd++] = G.K[k].s.pos;
    for (int si = 0; si < G.ns; si++) {
        school *s = &G.S[si];
        s->t -= dt;
        if (s->t <= 0) {   /* the school's wandering goal */
            float a = frr(0, TAU), r = frr(0, s->rad);
            s->goal = v3(s->home.x + cosf(a) * r, lerpf(s->ymin, s->ymax, frand()), s->home.z + sinf(a) * r);
            s->t = s->n > 1 ? frr(6, 14) : frr(3, 9);
        }
        vec3 cen = v3(0, 0, 0), avg = v3(0, 0, 0);
        for (int i = 0; i < s->n; i++) { cen = v3_add(cen, G.F[s->first + i].p); avg = v3_add(avg, G.F[s->first + i].v); }
        cen = v3_scale(cen, 1.0f / s->n); avg = v3_scale(avg, 1.0f / s->n);
        float threat = 0; vec3 away = v3(0, 0, 0);
        for (int d = 0; d < nd; d++) { vec3 q = v3_sub(cen, dol[d]); float l = v3_len(q); if (l < 14) { threat = fmaxf(threat, 1 - l / 14); away = v3_add(away, v3_scale(q, 1 / (l + 0.1f))); } }
        s->flee += ((threat > 0 ? 1.0f : 0.0f) - s->flee) * dt * (threat > 0 ? 3.0f : 0.4f);
        if (threat > 0.6f && s->n > 1 && G.ev_scatter == 0 && s->sp != SP_JELLY) G.ev_scatter = 1;
        for (int i = 0; i < s->n; i++) {
            fish *f = &G.F[s->first + i];
            vec3 acc = v3(0, 0, 0);
            if (s->sp == SP_JELLY) {
                f->phase += dt * 2.2f;
                float pulse = fmaxf(sinf(f->phase), 0);
                vec3 to = v3_sub(s->goal, f->p);
                f->v = v3_add(v3_scale(f->v, 1 - dt * 0.5f), v3_scale(v3_norm(to), dt * 0.05f));
                f->v.y += pulse * dt * 0.12f - dt * 0.04f;
                f->p = v3_add(f->p, v3_scale(f->v, dt));
                f->p.y = clampf(f->p.y, ground_h(f->p.x, f->p.z) + 1, -1.2f);
                continue;
            }
            /* toward the goal and the school centre, aligned with the school */
            acc = v3_add(acc, v3_scale(v3_norm(v3_sub(s->goal, f->p)), 0.6f));
            if (s->n > 1) {
                acc = v3_add(acc, v3_scale(v3_sub(cen, f->p), 0.25f * s->tight));
                acc = v3_add(acc, v3_scale(v3_sub(avg, f->v), 0.8f));
                float sep = f->len * 1.1f;
                for (int j = 0; j < s->n; j++) {
                    if (j == i) continue;
                    vec3 q = v3_sub(f->p, G.F[s->first + j].p);
                    if (fabsf(q.x) > sep || fabsf(q.y) > sep || fabsf(q.z) > sep) continue;
                    float l2 = v3_dot(q, q);
                    if (l2 < sep * sep && l2 > 1e-6f) acc = v3_add(acc, v3_scale(q, fminf(1.2f / l2 * f->len, 6.0f / sqrtf(l2))));
                }
            }
            /* flee the dolphins: a flash expansion away from the nearest */
            float fl = 0;
            for (int d = 0; d < nd; d++) {
                vec3 q = v3_sub(f->p, dol[d]); float l = v3_len(q);
                float R = s->n > 1 ? 5.5f : 3.0f;
                if (l < R) { acc = v3_add(acc, v3_scale(q, (R - l) / (l + 0.1f) * 6.0f)); fl = fmaxf(fl, 1 - l / R); }
            }
            if (fl > 0.3f && f->cool <= 0) f->cool = 1.2f;
            f->cool -= dt;
            /* stay off the floor, below the surface, out of the rocks */
            float g = ground_h(f->p.x, f->p.z);
            if (f->p.y < g + 1.0f) acc.y += (g + 1.0f - f->p.y) * 4;
            if (f->p.y > -0.7f) acc.y -= (f->p.y + 0.7f) * 6;
            if (f->p.y < s->ymin) acc.y += 0.5f; if (f->p.y > s->ymax) acc.y -= 0.5f;
            f->v = v3_add(f->v, v3_scale(acc, dt * 2.0f));
            float spmax = s->spd * (1 + (f->cool > 0 ? 2.2f : 0) + s->flee * 0.6f), sp = v3_len(f->v);
            float spmin = s->spd * (s->n > 1 ? 0.55f : 0.0f);
            if (sp > spmax) f->v = v3_scale(f->v, spmax / sp);
            else if (sp < spmin && sp > 1e-4f) f->v = v3_scale(f->v, spmin / sp);
            f->v.y *= 1 - dt * 1.5f;   /* fish swim mostly level */
            f->p = v3_add(f->p, v3_scale(f->v, dt));
            if (s->n == 1 && (G.t + f->var * 10) - floorf((G.t + f->var * 10) / 4) * 4 < 0.02f) collide(&f->p, 0.15f);
            sp = v3_len(f->v);
            f->phase += dt * (4 + sp / f->len * 2.2f);
        }
    }
}

/* ---------------------------------------------------------------- the player */
static int pad_active(const mgs_input *in) { return in->pad_connected || in->kbd_connected; }
static float near_surface(void) { return wave_h(G.P.pos.x, G.P.pos.z, G.t); }
static void blowhole(vec3 *o) { dpose p = sw_pose(&G.P); *o = v3_add(p.pos, v3_add(v3_scale(p.fwd, 0.23f * p.len), v3_scale(p.up, 0.09f * p.len))); }

static int nearest_unfound(float *dist) {
    int best = -1; float bd = 1e9f;
    for (int k = 0; k < NKIN; k++) { if (G.K[k].found) continue; float d = v3_len(v3_sub(G.K[k].s.pos, G.P.pos)); if (d < bd) { bd = d; best = k; } }
    if (dist) *dist = bd;
    return best;
}

/* autopilot: a tour of the cove that finds the pod, surfacing to breathe on the way */
static void demo_input(float *lx, float *ly, float *thr, int *ping, int *whistle) {
    swimmer *p = &G.P;
    float dist; int k = nearest_unfound(&dist);
    vec3 target;
    float sh = near_surface();
    static int going_up;
    if (G.breath < 0.4f) going_up = 1;
    if (G.breath > 0.98f) going_up = 0;
    if (k < 0) { float a = G.t * 0.05f; target = v3(cosf(a) * 60, -6, sinf(a) * 60 + 20); }
    else target = G.K[k].s.pos;
    if (going_up) target = v3_add(p->pos, v3_add(v3_scale(v3(sinf(p->yaw), 0, cosf(p->yaw)), 12), v3(0, (sh - p->pos.y) + 2.0f, 0)));
    vec3 to = v3_sub(target, p->pos);
    float want_yaw = atan2f(to.x, to.z), dy = remainderf(want_yaw - p->yaw, TAU);
    float hd = sqrtf(to.x * to.x + to.z * to.z);
    float want_pitch = atan2f(to.y, fmaxf(hd, 4.0f));
    if (!going_up && p->pos.y > -1.5f && G.breath > 0.9f) want_pitch = fminf(want_pitch, -0.35f);
    float g = ground_h(p->pos.x + sinf(p->yaw) * 6, p->pos.z + cosf(p->yaw) * 6);
    if (p->pos.y < g + 3) want_pitch = fmaxf(want_pitch, 0.4f);
    *lx = clampf(-dy * 1.5f, -1, 1);
    *ly = clampf((want_pitch - p->pitch) * 2.0f, -1, 1);
    *thr = going_up ? 0.9f : (dist < 20 ? 0.3f : 0.75f);
    G.demo_t -= 1.0f / 60;
    *ping = 0; *whistle = 0;
    if (G.demo_t <= 0) { G.demo_t = 9; if (((int)G.t / 9) % 2) *ping = 1; else *whistle = 1; }
}

static void kin_update(float dt) {
    dpose pp = sw_pose(&G.P);
    for (int k = 0; k < NKIN; k++) {
        kin *q = &G.K[k]; swimmer *s = &q->s;
        vec3 target; float spd;
        if (!q->found) {
            q->orbit += dt * (k == K_PIP ? 0.5f : 0.25f);
            target = v3(q->home.x + cosf(q->orbit) * q->orbit_r, q->depth + sinf(q->orbit * 0.7f) * 1.0f, q->home.z + sinf(q->orbit) * q->orbit_r);
            spd = 1.6f;
            q->call_t -= dt;
            if (q->call_t <= 0) { q->call_t = frr(9, 14); G.ev_kin = k + 1; G.ev_kin_pos = s->pos; }
            float d = v3_len(v3_sub(s->pos, G.P.pos));
            if (d < 7.5f && !G.scene) {
                q->found = 1; G.found++; G.ev_reunion = k + 1; G.flash = 0.25f;
                char a[96], b[96]; snprintf(a, sizeof a, "%s!", q->name);
                snprintf(b, sizeof b, G.found < NKIN ? "You found %s. %d of the pod still to find." : "You found %s. The pod is together again.", q->who, NKIN - G.found);
                say(a, b, 5);
                if (G.found == NKIN) { G.all_found = 1; G.done_t = 0; G.ev_done = 1; }
            }
        } else {
            vec3 sl = q->slot;
            target = v3_add(pp.pos, v3_add(v3_scale(pp.right, sl.x), v3_add(v3_scale(v3(0, 1, 0), sl.y), v3_scale(pp.fwd, -sl.z))));
            float sh = wave_h(target.x, target.z, G.t);
            if (target.y > sh - 0.3f) target.y = sh - 0.3f;
            spd = G.P.speed + v3_len(v3_sub(target, s->pos)) * 0.9f;
            if (G.all_found && G.airborne && k != K_PIP) target.y = G.P.pos.y;   /* the pod leaps together */
        }
        vec3 to = v3_sub(target, s->pos); float d = v3_len(to);
        float want_yaw = atan2f(to.x, to.z), dy = remainderf(want_yaw - s->yaw, TAU);
        float want_pitch = clampf(atan2f(to.y, sqrtf(to.x * to.x + to.z * to.z) + 0.5f), -1.0f, 1.0f);
        if (d < 0.6f) { want_yaw = G.P.yaw; dy = remainderf(want_yaw - s->yaw, TAU); want_pitch = G.P.pitch * 0.5f; }
        float tr = clampf(dy * 2.0f, -1.6f, 1.6f);
        s->yaw += tr * dt; s->pitch += (want_pitch - s->pitch) * dt * 2.0f;
        s->roll += (-tr * 0.35f - s->roll) * dt * 3.0f; s->turn += (tr * 0.12f - s->turn) * dt * 4.0f;
        float ws = clampf(spd, 0.6f, 9.0f);
        s->speed += (ws - s->speed) * dt * 1.5f;
        s->pos = v3_add(s->pos, v3_scale(sw_fwd(s), s->speed * dt));
        if (d > 0.1f && q->found) s->pos = v3_add(s->pos, v3_scale(to, dt * 0.5f));
        collide(&s->pos, 0.35f * s->len);
        float sh = wave_h(s->pos.x, s->pos.z, G.t);
        if (!(G.all_found && G.airborne) && s->pos.y > sh - 0.2f) s->pos.y = sh - 0.2f;
        s->beat = 0.5f + s->speed * 0.28f / (s->len / 2.6f); s->amp = 0.035f + 0.012f * s->speed;
        s->phase += dt * TAU * s->beat;
        s->flip = 0.1f * sinf(G.t * 0.7f + k);
        q->seen -= dt;
    }
}

static void game_update(mgs_input *in, float dt) {
    G.t += dt;
    G.title -= dt; G.msg_t -= dt; G.flash = fmaxf(G.flash - dt, 0);
    swimmer *p = &G.P;
    float lx, ly, thr; int ping, whistle, dash;
    G.demo = !pad_active(in) && !G.scene;
    if (G.demo) { demo_input(&lx, &ly, &thr, &ping, &whistle); dash = 0; }
    else {
        lx = in->lx; ly = in->ly; thr = in->rt; ping = !!(in->pressed & MGS_A); whistle = !!(in->pressed & (MGS_X | MGS_Y)); dash = !!(in->pressed & MGS_B);
        if (fabsf(lx) < 0.12f) lx = 0; if (fabsf(ly) < 0.12f) ly = 0;
        if (in->pressed & MGS_RB) G.cam_far ^= 1;
        if (in->held & MGS_LB) thr = fmaxf(thr, 0.5f);
        if (getenv("SW_INVERT")) ly = -ly;
    }
    if (G.scene) { lx = ly = 0; thr = 0.3f; ping = whistle = dash = 0; }
    float sh = near_surface();
    int under = p->pos.y < sh - 0.05f;

    /* breathing */
    if (!G.airborne && !G.at_surface) G.breath -= dt / 75.0f * (G.dash > 0 ? 2.0f : 1.0f);
    if (G.at_surface || G.airborne) G.breath += dt * 0.32f;
    G.breath = clampf(G.breath, 0, 1);
    float danger = smoothstepf(0.25f, 0.04f, G.breath) * (G.at_surface || G.airborne ? 0 : 1);
    G.danger += (danger - G.danger) * dt * 2.0f;
    if (G.breath <= 0 && !G.forced) { G.forced = 1; say("Air!", "Your lungs are burning. Up to the light!", 3.5f); G.ev_gasp = 1; }
    else if (G.breath < 0.22f && G.breath + dt / 75.0f >= 0.22f && !G.scene) say("Low on air", "Swim up and breathe.", 3);
    if (G.forced) {   /* out of air: the dolphin heads for the surface on its own, you only steer */
        ly = clampf((1.0f - p->pitch) * 2, -1, 1); thr = 1;
        if (G.at_surface) G.forced = 0;
    }

    /* steering */
    G.dash_cool -= dt; G.dash -= dt;
    if (dash && G.dash_cool <= 0) { G.dash = 1.3f; G.dash_cool = 3.0f; G.ev_dash = 1; }
    if (!G.airborne && !G.scene) {
        float yr = -lx * 1.5f;
        p->yaw += yr * dt;
        float pr = ly * 1.3f;
        if (G.at_surface && pr > 0) pr = 0;   /* at the surface, up does nothing more */
        p->pitch = clampf(p->pitch + pr * dt, -1.35f, 1.35f);
        if (ly == 0 && !G.forced && !G.demo) p->pitch *= 1 - dt * 0.35f;   /* level out gently */
        p->roll += (-yr * 0.35f - p->roll) * dt * 3;
        p->turn += (yr * 0.15f - p->turn) * dt * 4;
        float target = 1.4f + thr * 5.6f + (G.dash > 0 ? 5.0f : 0);
        p->speed += (target - p->speed) * dt * (target > p->speed ? 1.6f : 0.8f);
    }
    if (G.scene) { p->speed = 1.8f; }

    vec3 f = sw_fwd(p);
    if (G.airborne) {
        G.vel.y -= 9.8f * dt;
        p->pos = v3_add(p->pos, v3_scale(G.vel, dt));
        float hs = sqrtf(G.vel.x * G.vel.x + G.vel.z * G.vel.z);
        p->pitch = atan2f(G.vel.y, hs);
        if (p->pos.y < sh && G.vel.y < 0) {
            G.airborne = 0; G.ev_splash = 1; G.ev_splash_size = 1.0f; splash_fx(p->pos, 1.0f);
            p->speed = fmaxf(v3_len(G.vel) * 0.8f, 3);
        }
    } else if (!G.hold) {
        G.vel = v3_scale(f, p->speed);
        vec3 np = v3_add(p->pos, v3_scale(G.vel, dt));
        float nsh = wave_h(np.x, np.z, G.t);
        /* crossing the surface fast and steep: breach */
        if (np.y > nsh - 0.1f && G.vel.y > 3.2f && !G.forced) {
            G.airborne = 1; G.at_surface = 0; G.ev_breach = 1; G.ev_splash = 1; G.ev_splash_size = 0.7f; splash_fx(np, 0.7f);
            G.vel = v3_scale(G.vel, 1.12f);
        } else if (np.y > nsh - 0.32f) {   /* ride the surface: back and blowhole out of the water */
            np.y = nsh - 0.32f;
            if (p->pitch > 0) p->pitch *= 1 - dt * 3;
        }
        p->pos = np;
        if (collide(&p->pos, 0.32f)) { p->speed *= 1 - dt * 2; if (p->pitch < 0) p->pitch *= 1 - dt * 4; }
    }
    /* soft walls round the cove */
    float bx = clampf(p->pos.x, -185, 185), bz = clampf(p->pos.z, -150, 190);
    if (bx != p->pos.x || bz != p->pos.z) { float wy = atan2f(-p->pos.x, -p->pos.z + 30); p->yaw += remainderf(wy - p->yaw, TAU) * dt * 1.5f; p->pos.x = bx; p->pos.z = bz; }
    sh = near_surface();
    int at = !G.airborne && p->pos.y > sh - 0.45f;
    if (at && !G.at_surface) {   /* breaking the surface: the blow */
        vec3 bh; blowhole(&bh);
        if (G.under_t > 3 || G.breath < 0.9f) { G.ev_blow = 1; blow_fx(bh); }
        G.surf_t = 0;
    }
    if (!at && G.at_surface && !G.airborne) {   /* diving: a trail of bubbles from the blowhole */
        vec3 bh; blowhole(&bh);
        for (int i = 0; i < 40; i++) spawn(v3_add(bh, v3(frr(-0.2f, 0.2f), frr(-0.6f, 0), frr(-0.2f, 0.2f))), v3(frr(-0.2f, 0.2f), frr(0.1f, 0.8f), frr(-0.2f, 0.2f)), frr(1, 3), frr(0.02f, 0.07f), 0);
        G.ev_splash = 1; G.ev_splash_size = 0.25f;
    }
    G.at_surface = at;
    if (at || G.airborne) G.under_t = 0; else G.under_t += dt;
    if (G.dash > 0 && under && frand() < 0.5f) { vec3 bh; blowhole(&bh); spawn(bh, v3(0, 0.5f, 0), 2, frr(0.02f, 0.05f), 0); }

    /* body animation */
    float beat_hz = G.airborne ? 0.4f : 0.45f + p->speed * 0.24f;
    p->phase += dt * TAU * beat_hz;
    float amp_t = G.airborne ? 0.02f : 0.04f + 0.011f * p->speed;
    p->amp += (amp_t - p->amp) * dt * 3;
    p->flip = (G.airborne ? 0.5f : 0.1f) + 0.12f * sinf(G.t * 1.3f) + p->turn * 2;

    /* sonar and whistle */
    if (ping && G.sonar_t <= 0) {
        G.sonar_t = 3.0f; G.sonar_r = 0; G.ev_click = 1;
        for (int k = 0; k < NKIN; k++) if (!G.K[k].found && v3_len(v3_sub(G.K[k].s.pos, p->pos)) < 260) G.K[k].seen = 6;
    }
    if (G.sonar_t > 0) { G.sonar_t -= dt; G.sonar_r += dt * 38; }
    if (whistle && G.whistle_t <= 0) {
        G.whistle_t = 2.5f; G.ev_whistle = 1;
        float d; int k = nearest_unfound(&d);
        if (k >= 0) { G.answer = k + 1; G.answer_t = 1.2f + d / 300.0f; }
    }
    G.whistle_t -= dt;
    if (G.answer && (G.answer_t -= dt) <= 0) { int k = G.answer - 1; G.ev_kin = k + 1; G.ev_kin_pos = G.K[k].s.pos; G.K[k].call_t = frr(9, 14); G.K[k].seen = fmaxf(G.K[k].seen, 3); G.answer = 0; }

    kin_update(dt);
    fish_update(dt);
    parts_update(dt);
    if (G.all_found) G.done_t += dt;
    G.sun_t += dt;

    /* ---- camera: behind and above, following pitch, sliding through the surface ---- */
    float rx = pad_active(in) ? in->rx : 0, ry = pad_active(in) ? in->ry : 0;
    if (fabsf(rx) < 0.15f) rx = 0; if (fabsf(ry) < 0.15f) ry = 0;
    G.oyaw = rx != 0 ? clampf(G.oyaw - rx * dt * 2.2f, -PI, PI) : G.oyaw * (1 - dt * 1.2f);
    G.opitch = ry != 0 ? clampf(G.opitch - ry * dt * 1.5f, -0.9f, 0.9f) : G.opitch * (1 - dt * 1.2f);
    float tyaw = p->yaw + G.oyaw, tpitch = -p->pitch * 0.55f + 0.16f + G.opitch;
    if (G.airborne) tpitch = 0.1f;
    if (!G.cam_init) { G.cyaw = tyaw; G.cpitch = tpitch; }
    G.cyaw += remainderf(tyaw - G.cyaw, TAU) * fminf(dt * 3.0f, 1);
    G.cpitch += (tpitch - G.cpitch) * fminf(dt * 2.5f, 1);
    float dist = (G.cam_far ? 9.0f : 5.2f) + p->speed * 0.12f;
    vec3 look = v3_add(p->pos, v3(0, 0.25f, 0));
    vec3 back = v3(-sinf(G.cyaw) * cosf(G.cpitch), sinf(G.cpitch), -cosf(G.cyaw) * cosf(G.cpitch));
    vec3 cam = v3_add(look, v3_scale(back, dist));
    if (G.sc_cam) {   /* screenshot framing: explicit yaw / pitch / distance around the dolphin */
        vec3 b2 = v3(sinf(G.scy) * cosf(G.scp), sinf(G.scp), cosf(G.scy) * cosf(G.scp));
        cam = v3_add(look, v3_scale(b2, G.scd));
    }
    float g = ground_h(cam.x, cam.z) + 0.8f;
    if (cam.y < g) cam.y = g;
    if (!G.cam_init) { G.cam = cam; G.look = look; G.cam_init = 1; }
    float k = G.sc_cam ? 1 : fminf(dt * 6, 1);
    G.cam = v3_lerp(G.cam, cam, k); G.look = v3_lerp(G.look, look, fminf(dt * 10, 1));
    if (G.sc_cam) G.look = look;
    if (G.scene == 4) { G.cam.y = wave_h(G.cam.x, G.cam.z, G.t) + 0.015f; G.look.y = G.cam.y - 0.12f; }
    G.cam_under_prev = G.cam_under;
    G.cam_under = G.cam.y < wave_h(G.cam.x, G.cam.z, G.t);
    if (G.cam_under_prev && !G.cam_under) G.cam_surf_t = 0;
    G.cam_surf_t += dt;
}
