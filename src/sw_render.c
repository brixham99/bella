/* sw_render.c - GPU resources: programs, the baked texture layers and font, static world upload, HUD helpers. */

typedef struct {
    float vp[16], ivp[16];
    float cam[4], sun[4], sunc[4], sky[4], hor[4], water[4], k[4], dol[4], misc[4], res[4];
} frame_ubo;

#define CELL 25.0f
#define NCX 16
#define NCZ 16
typedef struct { int first, count, coarse; float lo[3], hi[3]; } cellr;
static cellr CELLS[NCX * NCZ];

typedef struct { float x, y, z, s, r, g, b, soft; } pv;
#define MAXP 9000
static pv PV[MAXP]; static int npv;
static inline void pt(vec3 p, float s, vec3 c, float soft) { if (npv < MAXP) PV[npv++] = (pv){ p.x, p.y, p.z, s, c.x, c.y, c.z, soft }; }

typedef struct { float x, y, u, v, r, g, b, a; } hv;
#define MAXH 16000
static hv HV[MAXH]; static int nhv;
typedef struct { int16_t x, y, w, h, xo, yo, adv4; } glyph;
static glyph GLY[190]; static int font_px = 60, font_asc = 48;

#define SURF_NA 128
#define SURF_NR 72
static struct {
    int iw, ih;
    GLuint P_caus, P_world, P_terrain, P_fish, P_surf, P_sky, P_rays, P_pts, P_bright, P_blur, P_final, P_hud;
    GLint u_tl, u_tl2, u_fsp, u_pts_px, u_blur_dir, u_post, u_post2, u_hud_screen;
    GLuint ubo;
    GLuint vaoWorld, vboWorld, vaoDyn, vboDyn, vaoTer, vboTer, iboTer, vaoSurf, vboSurf, iboSurf, vaoPts, vboPts, vaoHud, vboHud, vaoEmpty;
    GLuint vaoFish[NSP], vboFishT[NSP], vboFishI[NSP]; int nfishv[NSP];
    int nsurfi;
    GLuint texAlb, texDet, texFont, causTex, fboCaus, noiseTex;
    GLuint sceneTex, depthTex, fboScene, ldrTex, fboLdr, raysTex, fboRays; int rw, rh;
    GLuint b1, b2, c1, c2, fb1, fb2, fc1, fc2; int bw, bh, cw, ch;
    mat4 vp; plane fr[6];
    int tris, draws;
} R;

static GLuint mkprog(const char *name, const char *vs, const char *fs) {
    const char *v[4], *f[4];
    static const char *ver = "#version 310 es\n", *fver = "#version 310 es\n#define FRAG\n";
    v[0] = ver; v[1] = S_common_glsl; v[2] = vs; v[3] = 0;
    f[0] = fver; f[1] = S_common_glsl; f[2] = fs; f[3] = 0;
    return mgs_gl_program(name, v, f);
}
static GLuint tex2d(GLenum ifmt, int w, int h, GLenum fmt, GLenum type, GLenum filt, const void *data) {
    GLuint t; glGenTextures(1, &t); glBindTexture(GL_TEXTURE_2D, t);
    glTexImage2D(GL_TEXTURE_2D, 0, ifmt, w, h, 0, fmt, type, data);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, filt); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, filt == GL_LINEAR_MIPMAP_LINEAR ? GL_LINEAR : filt);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    return t;
}
static GLuint mkfbo(GLuint color, GLuint depth) {
    GLuint f; glGenFramebuffers(1, &f); glBindFramebuffer(GL_FRAMEBUFFER, f);
    if (color) glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, color, 0);
    if (depth) glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, depth, 0);
    GLenum st = glCheckFramebufferStatus(GL_FRAMEBUFFER);
    if (st != GL_FRAMEBUFFER_COMPLETE) { fprintf(stderr, "swell: framebuffer incomplete 0x%x\n", st); exit(1); }
    return f;
}
static void vattr_world(void) {
    glEnableVertexAttribArray(0); glVertexAttribPointer(0, 3, GL_FLOAT, 0, sizeof(V), (void *)0);
    glEnableVertexAttribArray(1); glVertexAttribPointer(1, 3, GL_FLOAT, 0, sizeof(V), (void *)12);
    glEnableVertexAttribArray(2); glVertexAttribPointer(2, 2, GL_FLOAT, 0, sizeof(V), (void *)24);
    glEnableVertexAttribArray(3); glVertexAttribPointer(3, 4, GL_UNSIGNED_BYTE, 1, sizeof(V), (void *)32);
    glEnableVertexAttribArray(4); glVertexAttribPointer(4, 4, GL_UNSIGNED_BYTE, 0, sizeof(V), (void *)36);
}

static unsigned char *load_file(const char *path, long *len) {
    FILE *f = fopen(path, "rb"); if (!f) return 0;
    fseek(f, 0, SEEK_END); *len = ftell(f); fseek(f, 0, SEEK_SET);
    unsigned char *b = malloc(*len); if (fread(b, 1, *len, f) != (size_t)*len) { free(b); fclose(f); return 0; }
    fclose(f); return b;
}
static char g_asset_dir[512] = "assets";
static int load_textures(void) {
    char p[600]; long len; snprintf(p, sizeof p, "%s/swell.pak", g_asset_dir);
    unsigned char *b = load_file(p, &len);
    if (!b || memcmp(b, "HRPK", 4)) { fprintf(stderr, "swell: cannot read %s\n", p); return -1; }
    uint32_t hdr[5]; memcpy(hdr, b + 4, 20);
    int W = hdr[1], H = hdr[2], L = hdr[3]; uLongf raw = hdr[4];
    if (L != L_COUNT) { fprintf(stderr, "swell: pak has %d layers, expected %d\n", L, L_COUNT); return -1; }
    unsigned char *u = malloc(raw);
    if (uncompress(u, &raw, b + 24, len - 24) != Z_OK) { fprintf(stderr, "swell: bad pak data\n"); return -1; }
    free(b);
    float aniso = 0; int has_aniso = strstr((const char *)glGetString(GL_EXTENSIONS), "GL_EXT_texture_filter_anisotropic") != 0;
    if (has_aniso) glGetFloatv(0x84FF, &aniso);
    GLuint t[2]; glGenTextures(2, t);
    for (int k = 0; k < 2; k++) {
        glBindTexture(GL_TEXTURE_2D_ARRAY, t[k]);
        int levels = 1; for (int s = W; s > 1; s >>= 1) levels++;
        glTexStorage3D(GL_TEXTURE_2D_ARRAY, levels, GL_RGBA8, W, H, L);
        glTexSubImage3D(GL_TEXTURE_2D_ARRAY, 0, 0, 0, 0, W, H, L, GL_RGBA, GL_UNSIGNED_BYTE, u + (size_t)k * W * H * 4 * L);
        glGenerateMipmap(GL_TEXTURE_2D_ARRAY);
        glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR); glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_S, GL_REPEAT); glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_T, GL_REPEAT);
        if (has_aniso) glTexParameterf(GL_TEXTURE_2D_ARRAY, 0x84FE, fminf(4.0f, aniso));
    }
    R.texAlb = t[0]; R.texDet = t[1];
    free(u);
    printf("swell: %d texture layers %dx%d (albedo + detail)\n", L, W, H);
    snprintf(p, sizeof p, "%s/font.bin", g_asset_dir);
    b = load_file(p, &len);
    if (!b || memcmp(b, "HRFT", 4)) { fprintf(stderr, "swell: cannot read %s\n", p); return -1; }
    int32_t fh[5]; memcpy(fh, b + 4, 20);
    font_px = fh[2]; font_asc = fh[3]; int ng = fh[4] < 190 ? fh[4] : 190;
    memcpy(GLY, b + 24, sizeof(glyph) * ng);
    R.texFont = tex2d(GL_R8, fh[0], fh[1], GL_RED, GL_UNSIGNED_BYTE, GL_LINEAR_MIPMAP_LINEAR, b + 24 + sizeof(glyph) * fh[4]);
    glGenerateMipmap(GL_TEXTURE_2D);
    free(b);
    return 0;
}

/* static world: triangles binned into 25 m cells */
static int cell_index(float x, float z) {
    int i = (int)floorf((x - WX0) / CELL), j = (int)floorf((z - WZ0) / CELL);
    if (i < 0) i = 0; if (i >= NCX) i = NCX - 1; if (j < 0) j = 0; if (j >= NCZ) j = NCZ - 1;
    return j * NCX + i;
}
static void upload_world(void) {
    int nt = WM.n / 3; int *cnt = calloc(NCX * NCZ, sizeof(int)), *cid = malloc(sizeof(int) * nt);
    for (int t = 0; t < nt; t++) { V *v = &WM.v[t * 3]; cid[t] = cell_index((v[0].p[0] + v[1].p[0] + v[2].p[0]) / 3, (v[0].p[2] + v[1].p[2] + v[2].p[2]) / 3); cnt[cid[t]]++; }
    V *sorted = malloc(sizeof(V) * WM.n); int off = 0;
    for (int c = 0; c < NCX * NCZ; c++) { CELLS[c].first = off; CELLS[c].count = 0; off += cnt[c] * 3; for (int e = 0; e < 3; e++) { CELLS[c].lo[e] = 1e9f; CELLS[c].hi[e] = -1e9f; } }
    /* within each cell: coarse triangles first, then detail that distant cells skip */
    for (int pass = 0; pass < 2; pass++) {
    if (pass == 1) for (int c = 0; c < NCX * NCZ; c++) CELLS[c].coarse = CELLS[c].count;
    for (int t = 0; t < nt; t++) {
        if ((WM.d[t * 3] != 0) != pass) continue;
        cellr *c = &CELLS[cid[t]];
        for (int k = 0; k < 3; k++) { V *v = &WM.v[t * 3 + k]; sorted[c->first + c->count++] = *v; for (int e = 0; e < 3; e++) { c->lo[e] = fminf(c->lo[e], v->p[e] - 1.5f); c->hi[e] = fmaxf(c->hi[e], v->p[e] + 1.5f); } }
    }
    }
    glBindVertexArray(R.vaoWorld); glBindBuffer(GL_ARRAY_BUFFER, R.vboWorld);
    (void)0;
    glBufferData(GL_ARRAY_BUFFER, sizeof(V) * WM.n, sorted, GL_STATIC_DRAW); vattr_world();
    free(sorted); free(cnt); free(cid);
    /* terrain */
    glBindVertexArray(R.vaoTer); glBindBuffer(GL_ARRAY_BUFFER, R.vboTer);
    glBufferData(GL_ARRAY_BUFFER, sizeof(TV) * TG * TG, TVS, GL_STATIC_DRAW);
    glEnableVertexAttribArray(0); glVertexAttribPointer(0, 3, GL_FLOAT, 0, sizeof(TV), (void *)0);
    glEnableVertexAttribArray(1); glVertexAttribPointer(1, 3, GL_FLOAT, 0, sizeof(TV), (void *)12);
    glEnableVertexAttribArray(2); glVertexAttribPointer(2, 4, GL_UNSIGNED_BYTE, 1, sizeof(TV), (void *)24);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, R.iboTer);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, sizeof(uint32_t) * ntidx, TIDX, GL_STATIC_DRAW);
    /* fish templates */
    for (int s = 0; s < NSP; s++) {
        fmesh m = { 0 };
        if (s == SP_JELLY) build_jelly(&m); else build_fish(&m, s);
        R.nfishv[s] = m.n;
        glBindVertexArray(R.vaoFish[s]);
        glBindBuffer(GL_ARRAY_BUFFER, R.vboFishT[s]); glBufferData(GL_ARRAY_BUFFER, sizeof(FV) * m.n, m.v, GL_STATIC_DRAW);
        glEnableVertexAttribArray(0); glVertexAttribPointer(0, 3, GL_FLOAT, 0, sizeof(FV), (void *)0);
        glEnableVertexAttribArray(1); glVertexAttribPointer(1, 3, GL_FLOAT, 0, sizeof(FV), (void *)12);
        glEnableVertexAttribArray(2); glVertexAttribPointer(2, 2, GL_FLOAT, 0, sizeof(FV), (void *)24);
        glBindBuffer(GL_ARRAY_BUFFER, R.vboFishI[s]); glBufferData(GL_ARRAY_BUFFER, sizeof(float) * 8 * MAXF, 0, GL_STREAM_DRAW);
        glEnableVertexAttribArray(3); glVertexAttribPointer(3, 4, GL_FLOAT, 0, 32, (void *)0); glVertexAttribDivisor(3, 1);
        glEnableVertexAttribArray(4); glVertexAttribPointer(4, 4, GL_FLOAT, 0, 32, (void *)16); glVertexAttribDivisor(4, 1);
        free(m.v);
    }
    /* sea surface: a polar grid centred on the camera, dense close in */
    {
        float *g = malloc(sizeof(float) * 2 * SURF_NA * (SURF_NR + 1)); int n = 0;
        for (int r = 0; r <= SURF_NR; r++) {
            float rad = r == 0 ? 0 : 0.35f * (powf(1.115f, (float)r) - 1) + r * 0.25f;
            for (int a = 0; a < SURF_NA; a++) { float an = TAU * a / SURF_NA; g[n++] = cosf(an) * rad; g[n++] = sinf(an) * rad; }
        }
        uint32_t *ix = malloc(sizeof(uint32_t) * 6 * SURF_NA * SURF_NR); int m = 0;
        for (int r = 0; r < SURF_NR; r++) for (int a = 0; a < SURF_NA; a++) {
            uint32_t i0 = r * SURF_NA + a, i1 = r * SURF_NA + (a + 1) % SURF_NA, i2 = i0 + SURF_NA, i3 = i1 + SURF_NA;
            /* counter-clockwise seen from above (+y): front faces point up */
            ix[m++] = i0; ix[m++] = i1; ix[m++] = i3; ix[m++] = i0; ix[m++] = i3; ix[m++] = i2;
        }
        R.nsurfi = m;
        glBindVertexArray(R.vaoSurf); glBindBuffer(GL_ARRAY_BUFFER, R.vboSurf); glBufferData(GL_ARRAY_BUFFER, sizeof(float) * n, g, GL_STATIC_DRAW);
        glEnableVertexAttribArray(0); glVertexAttribPointer(0, 2, GL_FLOAT, 0, 8, (void *)0);
        glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, R.iboSurf); glBufferData(GL_ELEMENT_ARRAY_BUFFER, sizeof(uint32_t) * m, ix, GL_STATIC_DRAW);
        free(g); free(ix);
    }
}

static void gpu_init(int iw, int ih) {
    R.iw = iw; R.ih = ih;
    R.P_caus = mkprog("caustics", S_quad_vs, S_caus_fs);
    R.P_world = mkprog("world", S_world_vs, S_world_fs);
    R.P_terrain = mkprog("terrain", S_terrain_vs, S_terrain_fs);
    R.P_fish = mkprog("fish", S_fish_vs, S_fish_fs);
    R.P_surf = mkprog("surface", S_surf_vs, S_surf_fs);
    R.P_sky = mkprog("sky", S_quad_vs, S_sky_fs);
    R.P_rays = mkprog("rays", S_quad_vs, S_rays_fs);
    R.P_pts = mkprog("pts", S_pts_vs, S_pts_fs);
    R.P_bright = mkprog("bright", S_quad_vs, S_bright_fs);
    R.P_blur = mkprog("blur", S_quad_vs, S_blur_fs);
    R.P_final = mkprog("final", S_quad_vs, S_final_fs);
    R.P_hud = mkprog("hud", S_hud_vs, S_hud_fs);
    R.u_tl = glGetUniformLocation(R.P_terrain, "uL"); R.u_tl2 = glGetUniformLocation(R.P_terrain, "uL2");
    R.u_fsp = glGetUniformLocation(R.P_fish, "uSp");
    R.u_pts_px = glGetUniformLocation(R.P_pts, "uPx");
    R.u_blur_dir = glGetUniformLocation(R.P_blur, "uDir");
    R.u_post = glGetUniformLocation(R.P_final, "uPost"); R.u_post2 = glGetUniformLocation(R.P_final, "uPost2");
    R.u_hud_screen = glGetUniformLocation(R.P_hud, "uScreen");
    glGenBuffers(1, &R.ubo); glBindBuffer(GL_UNIFORM_BUFFER, R.ubo); glBufferData(GL_UNIFORM_BUFFER, sizeof(frame_ubo), 0, GL_DYNAMIC_DRAW);
    glBindBufferBase(GL_UNIFORM_BUFFER, 0, R.ubo);
    GLuint *vaos[] = { &R.vaoWorld, &R.vaoDyn, &R.vaoTer, &R.vaoSurf, &R.vaoPts, &R.vaoHud, &R.vaoEmpty };
    for (unsigned i = 0; i < sizeof vaos / sizeof vaos[0]; i++) glGenVertexArrays(1, vaos[i]);
    glGenVertexArrays(NSP, R.vaoFish); glGenBuffers(NSP, R.vboFishT); glGenBuffers(NSP, R.vboFishI);
    GLuint *bufs[] = { &R.vboWorld, &R.vboDyn, &R.vboTer, &R.iboTer, &R.vboSurf, &R.iboSurf, &R.vboPts, &R.vboHud };
    for (unsigned i = 0; i < sizeof bufs / sizeof bufs[0]; i++) glGenBuffers(1, bufs[i]);
    glBindVertexArray(R.vaoDyn); glBindBuffer(GL_ARRAY_BUFFER, R.vboDyn); glBufferData(GL_ARRAY_BUFFER, sizeof(V) * 60000, 0, GL_STREAM_DRAW); vattr_world();
    glBindVertexArray(R.vaoPts); glBindBuffer(GL_ARRAY_BUFFER, R.vboPts); glBufferData(GL_ARRAY_BUFFER, sizeof(pv) * MAXP, 0, GL_STREAM_DRAW);
    glEnableVertexAttribArray(0); glVertexAttribPointer(0, 4, GL_FLOAT, 0, sizeof(pv), (void *)0);
    glEnableVertexAttribArray(1); glVertexAttribPointer(1, 4, GL_FLOAT, 0, sizeof(pv), (void *)16);
    glBindVertexArray(R.vaoHud); glBindBuffer(GL_ARRAY_BUFFER, R.vboHud); glBufferData(GL_ARRAY_BUFFER, sizeof(hv) * MAXH, 0, GL_STREAM_DRAW);
    glEnableVertexAttribArray(0); glVertexAttribPointer(0, 2, GL_FLOAT, 0, sizeof(hv), (void *)0);
    glEnableVertexAttribArray(1); glVertexAttribPointer(1, 2, GL_FLOAT, 0, sizeof(hv), (void *)8);
    glEnableVertexAttribArray(2); glVertexAttribPointer(2, 4, GL_FLOAT, 0, sizeof(hv), (void *)16);
    glBindVertexArray(0);
    /* render targets */
    R.sceneTex = tex2d(GL_RGBA16F, iw, ih, GL_RGBA, GL_HALF_FLOAT, GL_LINEAR, 0);
    R.depthTex = tex2d(GL_DEPTH_COMPONENT24, iw, ih, GL_DEPTH_COMPONENT, GL_UNSIGNED_INT, GL_NEAREST, 0);
    R.fboScene = mkfbo(R.sceneTex, R.depthTex);
    R.ldrTex = tex2d(GL_RGBA8, iw, ih, GL_RGBA, GL_UNSIGNED_BYTE, GL_LINEAR, 0);
    R.fboLdr = mkfbo(R.ldrTex, 0);
    R.rw = iw / 2; R.rh = ih / 2;
    R.raysTex = tex2d(GL_RGBA16F, R.rw, R.rh, GL_RGBA, GL_HALF_FLOAT, GL_LINEAR, 0); R.fboRays = mkfbo(R.raysTex, 0);
    R.bw = iw / 4; R.bh = ih / 4; R.cw = iw / 8; R.ch = ih / 8;
    R.b1 = tex2d(GL_RGBA16F, R.bw, R.bh, GL_RGBA, GL_HALF_FLOAT, GL_LINEAR, 0); R.b2 = tex2d(GL_RGBA16F, R.bw, R.bh, GL_RGBA, GL_HALF_FLOAT, GL_LINEAR, 0);
    R.c1 = tex2d(GL_RGBA16F, R.cw, R.ch, GL_RGBA, GL_HALF_FLOAT, GL_LINEAR, 0); R.c2 = tex2d(GL_RGBA16F, R.cw, R.ch, GL_RGBA, GL_HALF_FLOAT, GL_LINEAR, 0);
    R.fb1 = mkfbo(R.b1, 0); R.fb2 = mkfbo(R.b2, 0); R.fc1 = mkfbo(R.c1, 0); R.fc2 = mkfbo(R.c2, 0);
    /* caustics, re-rendered every frame into a wrapping 256 x 256 texture */
    glGenTextures(1, &R.causTex); glBindTexture(GL_TEXTURE_2D, R.causTex);
    glTexStorage2D(GL_TEXTURE_2D, 9, GL_RGBA8, 256, 256);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
    R.fboCaus = mkfbo(R.causTex, 0);
    /* a wrapping noise texture: two fbm fields and the gradient of the first (ripples, clouds, light shafts) */
    {
        const int N = 256; uint8_t *px = malloc(N * N * 4); float *f = malloc(sizeof(float) * N * N);
        for (int pass = 0; pass < 2; pass++)
            for (int y = 0; y < N; y++) for (int x = 0; x < N; x++) {
                float v = 0, a = 0.5f, tot = 0; int per = 8;
                for (int o = 0; o < 5; o++) {
                    float fx = (float)x / N * per, fy = (float)y / N * per;
                    int ix = (int)floorf(fx), iy = (int)floorf(fy); float tx = fx - ix, ty = fy - iy;
                    tx = tx * tx * (3 - 2 * tx); ty = ty * ty * (3 - 2 * ty);
                    int s0 = pass * 977 + o * 131;
                    float h00 = hash2f((ix % per) + s0, (iy % per)), h10 = hash2f(((ix + 1) % per) + s0, (iy % per)), h01 = hash2f((ix % per) + s0, ((iy + 1) % per)), h11 = hash2f(((ix + 1) % per) + s0, ((iy + 1) % per));
                    v += a * (h00 + (h10 - h00) * tx + (h01 - h00) * ty + (h00 - h10 - h01 + h11) * tx * ty); tot += a; a *= 0.5f; per *= 2;
                }
                v /= tot;
                if (pass == 0) f[y * N + x] = v;
                px[(y * N + x) * 4 + pass] = u8c((v - 0.5f) * 1.8f + 0.5f);
            }
        for (int y = 0; y < N; y++) for (int x = 0; x < N; x++) {
            float gx = f[y * N + (x + 1) % N] - f[y * N + (x + N - 1) % N], gy = f[((y + 1) % N) * N + x] - f[((y + N - 1) % N) * N + x];
            px[(y * N + x) * 4 + 2] = u8c(0.5f + gx * 12); px[(y * N + x) * 4 + 3] = u8c(0.5f + gy * 12);
        }
        glGenTextures(1, &R.noiseTex); glBindTexture(GL_TEXTURE_2D, R.noiseTex);
        glTexStorage2D(GL_TEXTURE_2D, 9, GL_RGBA8, N, N);
        glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, N, N, GL_RGBA, GL_UNSIGNED_BYTE, px); glGenerateMipmap(GL_TEXTURE_2D);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
        free(px); free(f);
    }
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
}

static int box_visible(const plane *f, const float *lo, const float *hi) {
    for (int i = 0; i < 6; i++) {
        float x = f[i].a > 0 ? hi[0] : lo[0], y = f[i].b > 0 ? hi[1] : lo[1], z = f[i].c > 0 ? hi[2] : lo[2];
        if (f[i].a * x + f[i].b * y + f[i].c * z + f[i].d < 0) return 0;
    }
    return 1;
}
static float box_dist(const float *lo, const float *hi, vec3 p) {
    float dx = fmaxf(fmaxf(lo[0] - p.x, p.x - hi[0]), 0), dy = fmaxf(fmaxf(lo[1] - p.y, p.y - hi[1]), 0), dz = fmaxf(fmaxf(lo[2] - p.z, p.z - hi[2]), 0);
    return sqrtf(dx * dx + dy * dy + dz * dz);
}
static void quad(void) { glBindVertexArray(R.vaoEmpty); glDrawArrays(GL_TRIANGLES, 0, 3); }

/* ---- HUD ---- */
static void hquad(float x0, float y0, float x1, float y1, float u0, float v0, float u1, float v1, vec4 c) {
    if (nhv + 6 > MAXH) return;
    hv a = { x0, y0, u0, v0, c.x, c.y, c.z, c.w }, b = { x1, y0, u1, v0, c.x, c.y, c.z, c.w }, cc = { x1, y1, u1, v1, c.x, c.y, c.z, c.w }, d = { x0, y1, u0, v1, c.x, c.y, c.z, c.w };
    HV[nhv++] = a; HV[nhv++] = b; HV[nhv++] = cc; HV[nhv++] = a; HV[nhv++] = cc; HV[nhv++] = d;
}
static void hrect(float x, float y, float w, float h, vec4 c) { hquad(x, y, x + w, y + h, -1, 0, -1, 0, c); }
static void hring(float cx, float cy, float r0, float r1, vec4 c) {
    for (int i = 0; i < 24; i++) {
        float a0 = TAU * i / 24, a1 = TAU * (i + 1) / 24;
        if (nhv + 6 > MAXH) return;
        hv p0 = { cx + cosf(a0) * r0, cy + sinf(a0) * r0, -1, 0, c.x, c.y, c.z, c.w }, p1 = { cx + cosf(a0) * r1, cy + sinf(a0) * r1, -1, 0, c.x, c.y, c.z, c.w };
        hv p2 = { cx + cosf(a1) * r1, cy + sinf(a1) * r1, -1, 0, c.x, c.y, c.z, c.w }, p3 = { cx + cosf(a1) * r0, cy + sinf(a1) * r0, -1, 0, c.x, c.y, c.z, c.w };
        HV[nhv++] = p0; HV[nhv++] = p1; HV[nhv++] = p2; HV[nhv++] = p0; HV[nhv++] = p2; HV[nhv++] = p3;
    }
}
static void hdisc(float cx, float cy, float r, vec4 c) { hring(cx, cy, 0, r, c); }
static float text_w(const char *s, float size, int face) {
    float sc = size / font_px, w = 0;
    for (; *s; s++) { int c = (unsigned char)*s; if (c < 32 || c > 126) c = 32; w += GLY[face * 95 + c - 32].adv4 / 4.0f * sc; }
    return w;
}
static void text(float x, float y, float size, const char *s, vec4 col, int align, int face) {
    float sc = size / font_px, w = text_w(s, size, face);
    if (align == 1) x -= w * 0.5f; else if (align == 2) x -= w;
    for (int pass = 0; pass < 2; pass++) {
        float cx = x + (pass ? 0 : size * 0.05f), cy = y + (pass ? 0 : size * 0.06f);
        vec4 c = pass ? col : (vec4){ 0, 0, 0, col.w * 0.55f };
        for (const char *p = s; *p; p++) {
            int ch = (unsigned char)*p; if (ch < 32 || ch > 126) ch = 32;
            glyph *g = &GLY[face * 95 + ch - 32];
            if (ch != 32) {
                float x0 = cx + g->xo * sc, y0 = cy + (g->yo - font_asc) * sc;
                hquad(x0, y0, x0 + g->w * sc, y0 + g->h * sc, g->x / 1024.0f, g->y / 1024.0f, (g->x + g->w) / 1024.0f, (g->y + g->h) / 1024.0f, c);
            }
            cx += g->adv4 / 4.0f * sc;
        }
    }
}
