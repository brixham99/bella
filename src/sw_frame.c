/* sw_frame.c - one frame: sky / far water, seabed, rocks and kelp, dolphins, fish, jellies, the sea surface
 * (mirror above, Snell's window below), spray and bubbles, god rays, bloom, the waterline lens and the HUD. */

static int g_nohud; static float g_mute_t;
static mesh DM;
static float g_exposure = 1.0f;
#define NSNOW 900
static vec3 SNOW[NSNOW]; static int snow_init;
static float FI[MAXF * 8];

static vec3 sun_dir(void) {
    float el = (38 - 22 * smoothstepf(0, 1500, G.sun_t)) * PI / 180, az = -0.45f;
    return v3_norm(v3(sinf(az) * cosf(el), sinf(el), cosf(az) * cosf(el)));
}
static int project(vec3 p, float *sx, float *sy) {
    vec4 c = m4_xform(&R.vp, p);
    if (c.w <= 0.05f) return 0;
    *sx = (c.x / c.w * 0.5f + 0.5f) * R.iw; *sy = (1 - (c.y / c.w * 0.5f + 0.5f)) * R.ih;
    return 1;
}

static void build_hud(void) {
    nhv = 0;
    float W = R.iw, H = R.ih, u = H / 540.0f;
    vec4 white = { 1, 1, 1, 0.92f }, soft = { 0.85f, 0.95f, 1.0f, 0.75f };
    if (G.title > 0) {
        float a = clampf(G.title / 1.5f, 0, 1) * clampf((8 - G.title) / 1.0f, 0, 1);
        text(W * 0.5f, H * 0.36f, 96 * u, "Swell", (vec4){ 1, 1, 1, a }, 1, 0);
        text(W * 0.5f, H * 0.36f + 36 * u, 20 * u, "a bottlenose dolphin, a scattered pod, and a cove to search", (vec4){ 0.9f, 0.97f, 1, a * 0.9f }, 1, 1);
    }
    /* air: a row of bubbles, bottom left */
    {
        float x = 26 * u, y = H - 30 * u, r = 7.5f * u;
        float pulse = G.breath < 0.25f ? 0.5f + 0.5f * sinf(G.t * 8) : 1;
        text(x, y - 16 * u, 15 * u, "air", soft, 0, 0);
        for (int i = 0; i < 12; i++) {
            float f = clampf(G.breath * 12 - i, 0, 1);
            float cx = x + r + i * r * 2.5f;
            vec4 ring = G.breath < 0.25f ? (vec4){ 1, 0.55f, 0.4f, 0.55f + 0.4f * pulse } : (vec4){ 0.8f, 0.95f, 1, 0.6f };
            hring(cx, y, r * 0.8f, r, ring);
            if (f > 0) hdisc(cx, y, r * 0.78f * f, (vec4){ 0.75f, 0.92f, 1, 0.55f * f });
            hdisc(cx - r * 0.3f, y - r * 0.3f, r * 0.18f, (vec4){ 1, 1, 1, 0.7f * (f > 0.5f) });
        }
    }
    /* the pod, top left */
    {
        float x = 24 * u, y = 34 * u;
        text(x, y, 17 * u, "pod", soft, 0, 0);
        for (int k = 0; k < NKIN; k++) {
            float cx = x + 52 * u + k * 70 * u;
            vec4 c = G.K[k].found ? (vec4){ 0.8f, 1, 0.95f, 0.95f } : (vec4){ 1, 1, 1, 0.5f };
            if (G.K[k].found) hdisc(cx, y - 6 * u, 5 * u, c); else hring(cx, y - 6 * u, 3.6f * u, 5 * u, c);
            text(cx + 9 * u, y, 16 * u, G.K[k].name, c, 0, 1);
        }
    }
    /* depth */
    {
        char b[32]; float d = fmaxf(-G.P.pos.y, 0);
        if (G.airborne || G.at_surface) snprintf(b, sizeof b, "surface"); else snprintf(b, sizeof b, "%.0f m", d);
        text(W - 24 * u, 34 * u, 20 * u, b, soft, 2, 0);
    }
    /* sonar echoes and whistle answers: where the family is */
    for (int k = 0; k < NKIN; k++) {
        kin *q = &G.K[k]; if (q->found || q->seen <= 0) continue;
        float a = clampf(q->seen / 1.5f, 0, 1);
        float sx, sy; vec3 p = q->s.pos;
        int on = project(p, &sx, &sy) && sx > 30 * u && sx < W - 30 * u && sy > 50 * u && sy < H - 50 * u;
        float dist = v3_len(v3_sub(p, G.P.pos));
        char b[48]; snprintf(b, sizeof b, "%s  %.0f m", q->name, dist);
        float pulse = 0.5f + 0.5f * sinf(G.t * 5 + k);
        if (on) {
            hring(sx, sy, 14 * u + pulse * 4 * u, 16 * u + pulse * 4 * u, (vec4){ 0.6f, 0.95f, 1, 0.7f * a });
            text(sx, sy - 24 * u, 16 * u, b, (vec4){ 0.85f, 1, 1, 0.9f * a }, 1, 1);
        } else {   /* off screen: a marker on the edge pointing the way */
            vec3 cf = v3_norm(v3_sub(G.look, G.cam));
            vec3 cr = v3_norm(v3_cross(cf, v3(0, 1, 0))), cu = v3_cross(cr, cf);
            vec3 d = v3_sub(p, G.cam);
            float ex = v3_dot(d, cr), ey = v3_dot(d, cu);
            float l = sqrtf(ex * ex + ey * ey) + 1e-3f; ex /= l; ey /= l;
            float k2 = fminf((W * 0.5f - 40 * u) / fmaxf(fabsf(ex), 1e-3f), (H * 0.5f - 50 * u) / fmaxf(fabsf(ey), 1e-3f));
            float mx = W * 0.5f + ex * k2, my = H * 0.5f - ey * k2;
            hdisc(mx, my, 7 * u, (vec4){ 0.6f, 0.95f, 1, 0.8f * a });
            hring(mx, my, 10 * u + pulse * 4 * u, 12 * u + pulse * 4 * u, (vec4){ 0.6f, 0.95f, 1, 0.5f * a });
            text(mx - ex * 30 * u, my + ey * 26 * u + 5 * u, 15 * u, b, (vec4){ 0.85f, 1, 1, 0.85f * a }, 1, 1);
        }
    }
    if (G.msg_t > 0 && G.title <= 0.5f) {
        float a = clampf(G.msg_t, 0, 1);
        text(W * 0.5f, H * 0.78f, 34 * u, G.msg, (vec4){ 1, 1, 1, a }, 1, 0);
        if (G.msg2[0]) text(W * 0.5f, H * 0.78f + 28 * u, 18 * u, G.msg2, (vec4){ 0.9f, 0.97f, 1, a * 0.9f }, 1, 1);
    }
    if (G.all_found && G.done_t > 6 && G.done_t < 16) {
        float a = clampf((G.done_t - 6) / 1.5f, 0, 1) * clampf((16 - G.done_t) / 1.5f, 0, 1);
        text(W * 0.5f, H * 0.3f, 54 * u, "The pod is together", (vec4){ 1, 1, 1, a }, 1, 0);
        text(W * 0.5f, H * 0.3f + 30 * u, 18 * u, "The cove is yours to roam.", (vec4){ 0.9f, 0.97f, 1, a }, 1, 1);
    }
    if (g_mute_t > 0) text(W - 24 * u, H - 24 * u, 16 * u, mgs_audio_muted() ? "sound off" : "sound on", white, 2, 1);
    if (G.demo && G.title <= 0) text(W - 24 * u, H - 24 * u, 13 * u, "demo - connect a controller to swim", (vec4){ 1, 1, 1, 0.45f }, 2, 1);
}

static int g_off = -1, g_prof = -1;
static double PROF[16]; static int nprof_frames; static double prof_t0;
static void prof(int i) { if (!g_prof) return; glFinish(); double t = now_s(); if (i > 0) PROF[i] += (t - prof_t0) * 1000; prof_t0 = t; }
static const char *PROF_N[] = { "", "sky", "terrain", "world", "dolphins", "fish", "surface", "parts", "rays", "bloom", "final", "hud" };
static float g_rscale = 1.0f;   /* dynamic resolution: the 3D scene renders into a g_rscale part of the frame */
static void gl_render(void) {
    R.tris = R.draws = 0;
    if (g_off < 0) g_off = getenv("SW_OFF") ? atoi(getenv("SW_OFF")) : 0;
    if (g_prof < 0) g_prof = getenv("SW_PROF") != 0;
    prof(0);
    float aspect = (float)R.iw / R.ih, fov = 62 * PI / 180;
    mat4 proj = m4_perspective(fov, aspect, 0.1f, 1500.0f);
    mat4 view = m4_look_at(G.cam, G.look, v3(0, 1, 0));
    R.vp = m4_mul(proj, view); m4_frustum(&R.vp, R.fr);
    mat4 ivp = m4_inverse(R.vp);
    int under = G.cam_under;
    float cdepth = fmaxf(-G.cam.y, 0);
    /* eye adaptation: open up in the dim depths, squint on breaking the surface */
    float ex_t = under ? clampf(1.0f + cdepth * 0.008f, 1.0f, 1.25f) : 0.72f;
    g_exposure += (ex_t - g_exposure) * (ex_t < g_exposure ? 0.06f : 0.025f);

    vec3 sd = sun_dir();
    float low = smoothstepf(0.66f, 0.2f, sd.y);
    frame_ubo U; memset(&U, 0, sizeof U);
    memcpy(U.vp, R.vp.m, 64); memcpy(U.ivp, ivp.m, 64);
    U.cam[0] = G.cam.x; U.cam[1] = G.cam.y; U.cam[2] = G.cam.z; U.cam[3] = G.t;
    U.sun[0] = sd.x; U.sun[1] = sd.y; U.sun[2] = sd.z; U.sun[3] = under;
    vec3 sc = v3_lerp(v3(2.7f, 2.55f, 2.3f), v3(2.8f, 2.05f, 1.35f), low);
    U.sunc[0] = sc.x; U.sunc[1] = sc.y; U.sunc[2] = sc.z; U.sunc[3] = 1;
    U.sky[0] = 0.16f; U.sky[1] = 0.36f; U.sky[2] = 0.78f; U.sky[3] = G_WAVE;
    vec3 hz = v3_lerp(v3(0.66f, 0.78f, 0.9f), v3(0.85f, 0.75f, 0.65f), low * 0.6f);
    U.hor[0] = hz.x; U.hor[1] = hz.y; U.hor[2] = hz.z; U.hor[3] = 0.0012f;
    U.water[0] = 0.02f; U.water[1] = 0.12f; U.water[2] = 0.19f; U.water[3] = 0.022f;
    U.k[0] = 0.42f; U.k[1] = 0.085f; U.k[2] = 0.05f; U.k[3] = 1.0f;
    U.dol[0] = G.P.pos.x; U.dol[1] = G.P.pos.y; U.dol[2] = G.P.pos.z; U.dol[3] = G.sonar_r;
    U.misc[0] = G.cam_surf_t; U.misc[1] = G.danger; U.misc[2] = G.sonar_t > 0 ? clampf(G.sonar_t / 1.5f, 0, 1) : 0; U.misc[3] = 0.55f;
    int sw = (int)(R.iw * g_rscale + 0.5f) & ~1, shh = (int)(R.ih * g_rscale + 0.5f) & ~1;
    U.res[0] = (float)sw / R.iw; U.res[1] = (sw - 0.5f) / R.iw; U.res[2] = (shh - 0.5f) / R.ih; U.res[3] = 0;
    glBindBuffer(GL_UNIFORM_BUFFER, R.ubo); glBufferData(GL_UNIFORM_BUFFER, sizeof U, &U, GL_DYNAMIC_DRAW); glBindBufferBase(GL_UNIFORM_BUFFER, 0, R.ubo);

    /* this frame's caustics */
    glDisable(GL_DEPTH_TEST); glDisable(GL_BLEND);
    glBindFramebuffer(GL_FRAMEBUFFER, R.fboCaus); glViewport(0, 0, 256, 256);
    glUseProgram(R.P_caus); quad();
    glActiveTexture(GL_TEXTURE4); glBindTexture(GL_TEXTURE_2D, R.causTex); glGenerateMipmap(GL_TEXTURE_2D);
    glActiveTexture(GL_TEXTURE5); glBindTexture(GL_TEXTURE_2D, R.noiseTex);
    glBindFramebuffer(GL_FRAMEBUFFER, R.fboScene);
    glViewport(0, 0, sw, shh);
    glDepthMask(GL_TRUE); glClear(GL_DEPTH_BUFFER_BIT);
    glActiveTexture(GL_TEXTURE1); glBindTexture(GL_TEXTURE_2D_ARRAY, R.texAlb);
    glActiveTexture(GL_TEXTURE2); glBindTexture(GL_TEXTURE_2D_ARRAY, R.texDet);
    /* sky / open water backdrop */
    glDisable(GL_DEPTH_TEST); glDisable(GL_BLEND); glDisable(GL_CULL_FACE);
    if (!(g_off & 256)) { glUseProgram(R.P_sky); quad(); }
    prof(1);
    glEnable(GL_DEPTH_TEST); glDepthFunc(GL_LESS);
    float far_ok = under ? 64.0f : 1e9f;
    /* world first (rocks, kelp occlude the expensive seabed shader), nearest cells first for early-z */
    static int ord[4096]; static float od[4096]; int no = 0;
    glUseProgram(R.P_world);
    glBindVertexArray(R.vaoWorld);
    for (int c = 0; c < NCX * NCZ && !(g_off & 2); c++) {
        if (!CELLS[c].count || !box_visible(R.fr, CELLS[c].lo, CELLS[c].hi)) continue;
        float d = box_dist(CELLS[c].lo, CELLS[c].hi, G.cam); if (d > far_ok || (!under && CELLS[c].hi[1] < -1.0f && d > 28.0f)) continue;
        int j = no++; while (j > 0 && od[j - 1] > d) { od[j] = od[j - 1]; ord[j] = ord[j - 1]; j--; } od[j] = d; ord[j] = c;
    }
    for (int i = 0; i < no; i++) { int c = ord[i], n = od[i] > (under ? 26.0f : 40.0f) ? CELLS[c].coarse : CELLS[c].count; if (!n) continue; glDrawArrays(GL_TRIANGLES, CELLS[c].first, n); R.tris += n / 3; R.draws++; }
    prof(3);
    /* terrain */
    glUseProgram(R.P_terrain);
    glUniform4i(R.u_tl, L_SAND, L_SHINGLE, L_ROCK, L_CLIFF); glUniform4i(R.u_tl2, L_TURF, L_BEACH, 0, 0);
    glEnable(GL_CULL_FACE); glCullFace(GL_BACK);
    glBindVertexArray(R.vaoTer);
    no = 0;
    for (int c = 0; c < TCH * TCH && !(g_off & 1); c++) {
        tchunk *t = &TCHUNK[c];
        if (!box_visible(R.fr, t->lo, t->hi)) continue;
        float d = box_dist(t->lo, t->hi, G.cam); if (d > far_ok || (!under && t->hi[1] < -2.0f && d > 48.0f)) continue;
        int j = no++; while (j > 0 && od[j - 1] > d) { od[j] = od[j - 1]; ord[j] = ord[j - 1]; j--; } od[j] = d; ord[j] = c;
    }
    for (int i = 0; i < no; i++) { tchunk *t = &TCHUNK[ord[i]]; glDrawElements(GL_TRIANGLES, t->count, GL_UNSIGNED_INT, (void *)(sizeof(uint32_t) * t->first)); R.tris += t->count / 3; R.draws++; }
    prof(2);
    glDisable(GL_CULL_FACE);
    /* dolphins */
    DM.n = 0;
    { dpose p = sw_pose(&G.P); dolphin_mesh(&DM, &p); }
    for (int k = 0; k < NKIN; k++) {
        swimmer *s = &G.K[k].s;
        if (v3_len(v3_sub(s->pos, G.cam)) > (under ? 75 : 160) || !sphere_in_frustum(R.fr, s->pos, s->len)) continue;
        dpose p = sw_pose(s); dolphin_mesh(&DM, &p);
    }
    if (DM.n && !(g_off & 4)) {
        glUseProgram(R.P_world);   /* terrain now draws after the world, so rebind */
        glBindVertexArray(R.vaoDyn); glBindBuffer(GL_ARRAY_BUFFER, R.vboDyn);
        int n = DM.n < 60000 ? DM.n : 60000;
        glBufferData(GL_ARRAY_BUFFER, sizeof(V) * n, DM.v, GL_STREAM_DRAW);
        glDrawArrays(GL_TRIANGLES, 0, n); R.tris += n / 3; R.draws++;
    }
    prof(4);
    /* fish, instanced per species */
    glUseProgram(R.P_fish);
    for (int pass = 0; pass < 2; pass++) {
        if (pass == 1) {   /* jellies: glassy, blended, after everything solid */
            glEnable(GL_BLEND); glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA); glDepthMask(GL_FALSE);
        }
        for (int sp = 0; sp < NSP; sp++) {
            if ((sp == SP_JELLY) != (pass == 1)) continue;
            int n = 0;
            for (int i = 0; i < G.nf; i++) {
                fish *f = &G.F[i]; if (f->sp != sp) continue;
                float d = v3_len(v3_sub(f->p, G.cam));
                if (d > 70 || !sphere_in_frustum(R.fr, f->p, f->len)) continue;
                float hs = sqrtf(f->v.x * f->v.x + f->v.z * f->v.z);
                float *o = FI + n * 8;
                o[0] = f->p.x; o[1] = f->p.y; o[2] = f->p.z;
                o[3] = sp == SP_JELLY ? f->var * 6.28f + G.t * 0.05f : atan2f(f->v.x, f->v.z);
                o[4] = sp == SP_JELLY ? 0.15f * sinf(f->phase * 0.3f) : clampf(atan2f(f->v.y, hs + 1e-3f), -0.6f, 0.6f);
                o[5] = f->len; o[6] = f->phase; o[7] = f->var;
                n++;
            }
            if (!n || (g_off & 8)) continue;
            float bend = sp == SP_JELLY ? 0 : FSPEC[sp].bend, waves = sp == SP_JELLY ? 0 : FSPEC[sp].waves;
            glUniform4f(R.u_fsp, (float)sp, bend, waves, 0);
            glBindVertexArray(R.vaoFish[sp]); glBindBuffer(GL_ARRAY_BUFFER, R.vboFishI[sp]);
            glBufferData(GL_ARRAY_BUFFER, sizeof(float) * 8 * n, FI, GL_STREAM_DRAW);
            glDrawArraysInstanced(GL_TRIANGLES, 0, R.nfishv[sp], n); R.tris += R.nfishv[sp] / 3 * n; R.draws++;
        }
    }
    prof(5);
    /* the sea surface */
    glEnable(GL_BLEND); glBlendFunc(GL_ONE, GL_SRC_ALPHA); glDepthMask(GL_TRUE);
    glUseProgram(R.P_surf);
    glBindVertexArray(R.vaoSurf);
    if (!(g_off & 16)) glDrawElements(GL_TRIANGLES, R.nsurfi, GL_UNSIGNED_INT, 0); R.tris += R.nsurfi / 3; R.draws++;
    prof(6);
    /* particles: spray, bubbles, marine snow */
    npv = 0;
    for (int i = 0; i < G.npa; i++) {
        part *q = &G.PA[i]; float a = clampf(q->life / q->max * 2, 0, 1);
        if (q->kind == 0) pt(q->p, q->size, v3_scale(v3(0.55f, 0.8f, 0.85f), 0.9f * a), -1);
        else if (q->kind == 3) pt(q->p, q->size * 6, v3_scale(v3(0.9f, 0.93f, 0.95f), 0.25f * a), 0);
        else pt(q->p, q->size, v3_scale(v3(1.3f, 1.35f, 1.4f), a), 0.7f);
    }
    if (under || G.P.pos.y < 0) {
        if (!snow_init) { for (int i = 0; i < NSNOW; i++) SNOW[i] = v3(frr(-15, 15), frr(-15, 15), frr(-15, 15)); snow_init = 1; }
        for (int i = 0; i < NSNOW; i++) {
            vec3 o = SNOW[i];
            o.y -= G.t * 0.05f * (0.5f + (i % 7) * 0.1f); o.x += sinf(G.t * 0.2f + i) * 0.4f;
            vec3 p = v3(G.cam.x + remainderf(o.x - G.cam.x, 30), G.cam.y + remainderf(o.y - G.cam.y, 30), G.cam.z + remainderf(o.z - G.cam.z, 30));
            float sh = wave_h(p.x, p.z, G.t); if (p.y > sh - 0.1f) continue;
            float d = fmaxf(-p.y, 0);
            float br = 0.35f * expf(-d * 0.06f);
            pt(p, 0.02f + (i % 5) * 0.004f, v3(br * 0.7f, br, br * 0.95f), 0.3f);
        }
    }
    if (npv && !(g_off & 32)) {
        glBlendFunc(GL_ONE, GL_ONE); glDepthMask(GL_FALSE);
        glUseProgram(R.P_pts); glUniform1f(R.u_pts_px, shh / (2 * tanf(fov / 2)));
        glBindVertexArray(R.vaoPts); glBindBuffer(GL_ARRAY_BUFFER, R.vboPts);
        glBufferData(GL_ARRAY_BUFFER, sizeof(pv) * npv, PV, GL_STREAM_DRAW);
        glDrawArrays(GL_POINTS, 0, npv); R.draws++;
    }
    glDepthMask(GL_TRUE); glDisable(GL_BLEND); glDisable(GL_DEPTH_TEST);
    mgs_gl_mark(1);
    prof(7);
    /* god rays (under water only) */
    int rays = under && cdepth > 0.3f && !(g_off & 64);
    if (rays) {
        glBindFramebuffer(GL_FRAMEBUFFER, R.fboRays); glViewport(0, 0, R.rw, R.rh);
        glUseProgram(R.P_rays); glActiveTexture(GL_TEXTURE0); glBindTexture(GL_TEXTURE_2D, R.depthTex); quad();
    }
    prof(8);
    /* bloom */
    glBindFramebuffer(GL_FRAMEBUFFER, R.fb1); glViewport(0, 0, R.bw, R.bh);
    glUseProgram(R.P_bright); glActiveTexture(GL_TEXTURE0); glBindTexture(GL_TEXTURE_2D, R.sceneTex); quad();
    glUseProgram(R.P_blur);
    glBindFramebuffer(GL_FRAMEBUFFER, R.fb2); glUniform2f(R.u_blur_dir, 1, 0); glBindTexture(GL_TEXTURE_2D, R.b1); quad();
    glBindFramebuffer(GL_FRAMEBUFFER, R.fb1); glUniform2f(R.u_blur_dir, 0, 1); glBindTexture(GL_TEXTURE_2D, R.b2); quad();
    glViewport(0, 0, R.cw, R.ch);
    glBindFramebuffer(GL_FRAMEBUFFER, R.fc1); glUniform2f(R.u_blur_dir, 2, 0); glBindTexture(GL_TEXTURE_2D, R.b1); quad();
    glBindFramebuffer(GL_FRAMEBUFFER, R.fc2); glUniform2f(R.u_blur_dir, 0, 2); glBindTexture(GL_TEXTURE_2D, R.c1); quad();
    mgs_gl_mark(3);
    prof(9);
    /* final */
    glBindFramebuffer(GL_FRAMEBUFFER, R.fboLdr); glViewport(0, 0, R.iw, R.ih);
    glUseProgram(R.P_final);
    float drops = !under && G.cam_surf_t < 3.0f ? 1 - G.cam_surf_t / 3.0f : 0;
    glUniform4f(R.u_post, g_exposure, 0.32f, 0.45f, 0);
    glUniform4f(R.u_post2, drops, aspect, rays ? 1.0f : 0.0f, G.flash * 0.25f);
    glActiveTexture(GL_TEXTURE0); glBindTexture(GL_TEXTURE_2D, R.sceneTex);
    glActiveTexture(GL_TEXTURE1); glBindTexture(GL_TEXTURE_2D, R.b1);
    glActiveTexture(GL_TEXTURE2); glBindTexture(GL_TEXTURE_2D, R.c2);
    glActiveTexture(GL_TEXTURE3); glBindTexture(GL_TEXTURE_2D, R.raysTex);
    quad();
    mgs_gl_mark(4);
    prof(10);
    if (!g_nohud) {
        build_hud();
        if (nhv) {
            glEnable(GL_BLEND); glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
            glUseProgram(R.P_hud); glUniform2f(R.u_hud_screen, (float)R.iw, (float)R.ih);
            glActiveTexture(GL_TEXTURE0); glBindTexture(GL_TEXTURE_2D, R.texFont);
            glBindVertexArray(R.vaoHud); glBindBuffer(GL_ARRAY_BUFFER, R.vboHud);
            glBufferData(GL_ARRAY_BUFFER, sizeof(hv) * nhv, HV, GL_STREAM_DRAW);
            glDrawArrays(GL_TRIANGLES, 0, nhv); R.draws++;
            glDisable(GL_BLEND);
        }
    }
    prof(11);
    glActiveTexture(GL_TEXTURE0);
    if (g_prof && ++nprof_frames == 60) { printf("prof ms:"); for (int i = 1; i <= 11; i++) { printf(" %s %.2f", PROF_N[i], PROF[i] / 60); PROF[i] = 0; } printf("\n"); nprof_frames = 0; }
}
