precision highp float;
precision highp int;
precision highp sampler2DArray;
layout(std140, binding = 0) uniform Frame {
    mat4 uVP; mat4 uInvVP;
    vec4 uCam;      /* xyz camera, w time */
    vec4 uSun;      /* xyz toward the sun, w 1 if the camera is under water */
    vec4 uSunCol;   /* rgb sun, w daylight 0..1 */
    vec4 uSky;      /* rgb zenith, w wave scale */
    vec4 uHor;      /* rgb horizon haze, w air haze density */
    vec4 uWater;    /* rgb in-scatter colour of shallow water, w scattering per metre */
    vec4 uK;        /* rgb absorption per metre, w visibility scale */
    vec4 uDol;      /* xyz player dolphin, w sonar ring radius (m) */
    vec4 uMisc;     /* x seconds since surfacing, y breath danger 0..1, z sonar strength, w kelp sway */
    vec4 uRes;      /* x dynamic render scale, yz max uv of the rendered region */
};
#ifdef FRAG
layout(binding = 4) uniform sampler2D uCaus;
layout(binding = 5) uniform sampler2D uNoise;
#endif
float hash12(vec2 p) { vec3 p3 = fract(vec3(p.xyx) * 0.1031); p3 += dot(p3, p3.yzx + 33.33); return fract((p3.x + p3.y) * p3.z); }
float vnoise(vec2 p) { vec2 i = floor(p), f = fract(p); f = f * f * (3.0 - 2.0 * f);
    return mix(mix(hash12(i), hash12(i + vec2(1, 0)), f.x), mix(hash12(i + vec2(0, 1)), hash12(i + vec2(1, 1)), f.x), f.y); }

/* ---- the sea surface: four travelling swells (identical to wave_h() in sw_world.c) ---- */
const vec2 WK0 = vec2(0.38, 0.21), WK1 = vec2(-0.27, 0.52), WK2 = vec2(0.93, -0.44), WK3 = vec2(-1.3, -1.1);
float waveH(vec2 p) {
    float t = uCam.w;
    return (0.30 * sin(dot(p, WK0) + t * 2.06) + 0.17 * sin(dot(p, WK1) + t * 2.39)
          + 0.07 * sin(dot(p, WK2) + t * 3.17) + 0.035 * sin(dot(p, WK3) + t * 4.08)) * uSky.w;
}
vec2 waveG(vec2 p) {   /* gradient dh/dx, dh/dz */
    float t = uCam.w;
    return (WK0 * 0.30 * cos(dot(p, WK0) + t * 2.06) + WK1 * 0.17 * cos(dot(p, WK1) + t * 2.39)
          + WK2 * 0.07 * cos(dot(p, WK2) + t * 3.17) + WK3 * 0.035 * cos(dot(p, WK3) + t * 4.08)) * uSky.w;
}

/* ---- sky: zenith to horizon, warm glow round the sun, a soft deck of fair-weather cloud ---- */
vec3 skyCol(vec3 d) {
    float y = max(d.y, 0.0);
    vec3 c = mix(uHor.rgb, uSky.rgb, pow(y, 0.55));
    float s = max(dot(d, uSun.xyz), 0.0);
    c += uSunCol.rgb * (pow(s, 8.0) * 0.18 + pow(s, 64.0) * 0.35);
    if (d.y > 0.01) {
        vec2 q = d.xz / (d.y + 0.08) * 1.6 + vec2(uCam.w * 0.004, uCam.w * 0.002);
#ifdef FRAG
        float n = texture(uNoise, q * 0.06).r * 0.7 + texture(uNoise, q * 0.17 + 0.3).g * 0.3;
#else
        float n = vnoise(q);
#endif
        float cl = smoothstep(0.52, 0.78, n) * smoothstep(0.01, 0.2, d.y);
        vec3 cc = mix(uHor.rgb * 0.75, vec3(1.0, 0.97, 0.92) * (0.65 + 0.5 * uSunCol.w), 0.6 + 0.4 * n) + uSunCol.rgb * pow(s, 6.0) * 0.4;
        c = mix(c, cc, cl * 0.85);
    }
    return c;
}
vec3 sunDisc(vec3 d) { float s = max(dot(d, uSun.xyz), 0.0); return uSunCol.rgb * smoothstep(0.9993, 0.99965, s) * 40.0; }

/* sunlight bent down into the water */
vec3 sunWater() { return -refract(-uSun.xyz, vec3(0.0, 1.0, 0.0), 0.7519); }

/* light that the water itself scatters back toward us at a given depth */
vec3 inscatter(float depth) { return uWater.rgb * exp(-(uK.rgb + 0.03) * depth * 0.85) * (0.15 + 0.85 * uSunCol.w); }

/* fog along the camera -> P path: the under-water part absorbs and scatters, the air part hazes */
vec3 pathFog(vec3 c, vec3 P) {
    vec3 C = uCam.xyz;
    float L = length(P - C), yc = C.y, yp = P.y, fw;
    if (yc < 0.0 && yp < 0.0) fw = 1.0; else if (yc >= 0.0 && yp >= 0.0) fw = 0.0;
    else { float s = yc / (yc - yp); fw = yc < 0.0 ? s : 1.0 - s; }
    float seg = L * fw;
    if (seg > 0.0) {
        float d0 = max(-yc, 0.0), d1 = max(-yp, 0.0);
        vec3 T = exp(-(uK.rgb * 0.5 + uWater.w) * seg * uK.w);
        vec3 Li = inscatter((d0 + d1) * 0.5);
        c = c * T + Li * (1.0 - T);
    }
    float air = L * (1.0 - fw);
    if (air > 0.0) { float h = 1.0 - exp(-air * uHor.w); c = mix(c, uHor.rgb * (0.7 + 0.3 * uSunCol.w), h); }
    return c;
}

/* dancing caustics: rendered each frame into a tileable texture (caus.fs), sampled twice at unrelated scales */
float caustic(vec3 P) {
#ifdef FRAG
    vec3 L = sunWater();
    vec2 q = P.xz + L.xz / L.y * (-P.y);
    float c1 = texture(uCaus, q * 0.142).r, c2 = texture(uCaus, q * 0.093 + vec2(0.37, 0.71)).r;
    return (c1 + c2) * 1.6 + c1 * c2 * 2.0;
#else
    return 1.0;
#endif
}
/* the one lighting model: sun (bent and dimmed below the surface, with caustics) + sky / water ambient */
vec3 lightAt(vec3 P, vec3 N, vec3 V, vec3 alb, float rough, float spec, float ao, float trans) {
    float d = max(-P.y, 0.0);
    bool under = true;
    if (P.y > -0.75) under = P.y < waveH(P.xz);
    vec3 L = under ? sunWater() : uSun.xyz;
    vec3 att = under ? exp(-(uK.rgb + 0.015) * d) : vec3(1.0);
    float ndl = max(dot(N, L), 0.0), back = max(dot(-N, L), 0.0) * trans;
    float cs = 1.0;
    if (under) { float ca = caustic(P); cs = mix(1.0, 0.45 + ca * 1.7, exp(-d * 0.07) * smoothstep(0.1, 0.85, N.y)); }
    vec3 sun = uSunCol.rgb * att * cs;
    vec3 amb;
    if (under) amb = inscatter(d) * 2.2 * (0.45 + 0.55 * max(N.y * 0.5 + 0.5, 0.0)) + inscatter(d + 2.0) * 1.1 * max(-N.y, 0.0);
    else amb = uSky.rgb * (0.55 + 0.45 * N.y) * 0.9 + uHor.rgb * 0.15 + vec3(0.12, 0.1, 0.07) * max(-N.y, 0.0) * uSunCol.w;
    vec3 H = normalize(L + V + vec3(0.0, 1e-4, 0.0));
    rough = clamp(rough, 0.06, 1.0);
    float sh = 2.0 / (rough * rough) - 2.0;
    float sp = exp2(min(sh, 600.0) * log2(clamp(dot(N, H), 1e-4, 1.0))) * (sh + 8.0) / 25.0 * spec * mix(0.04, 1.0, pow(clamp(1.0 - dot(H, V), 0.0, 1.0), 5.0)) * 4.0;
    return (alb * (sun * (ndl + back * 0.6) + amb) * ao) + sun * sp * ndl;
}
#ifdef FRAG
vec3 perturb(vec3 N, vec3 P, vec2 uv, vec2 nxy, float strength) {
    vec3 dp1 = dFdx(P), dp2 = dFdy(P); vec2 du1 = dFdx(uv), du2 = dFdy(uv);
    vec3 dp2perp = cross(dp2, N), dp1perp = cross(N, dp1);
    vec3 T = dp2perp * du1.x + dp1perp * du2.x, B = dp2perp * du1.y + dp1perp * du2.y;
    float im = inversesqrt(max(max(dot(T, T), dot(B, B)), 1e-12));
    vec2 n = (nxy * 2.0 - 1.0) * strength;
    return normalize(T * im * n.x + B * im * n.y + N * sqrt(max(1.0 - dot(n, n), 0.0)));
}
#endif
/* the sonar ping: a thin bright shell sweeping out from the dolphin */
vec3 sonarGlow(vec3 P) {
    if (uMisc.z <= 0.0) return vec3(0.0);
    float d = length(P - uDol.xyz), r = uDol.w;
    float s = exp(-(d - r) * (d - r) * 1.96) * uMisc.z;
    return vec3(0.25, 0.65, 0.8) * s * 0.6;
}
