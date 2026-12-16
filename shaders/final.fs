in vec2 vUV;
layout(binding = 0) uniform sampler2D uScene;
layout(binding = 1) uniform sampler2D uBloom1;
layout(binding = 2) uniform sampler2D uBloom2;
layout(binding = 3) uniform sampler2D uRays;
uniform vec4 uPost;    /* exposure, bloom, vignette, fade-to-black */
uniform vec4 uPost2;   /* droplets 0..1, aspect, rays on, flash */
layout(location = 0) out vec4 oC;
float ign(vec2 p) { return fract(52.9829189 * fract(dot(p, vec2(0.06711056, 0.00583715)))); }
/* water drops left on the lens after breaking the surface: each refracts a little flipped world */
vec3 drops(vec2 uv, float t) {
    vec2 g = vec2(uv.x * uPost2.y, uv.y) * 7.0;
    vec3 o = vec3(0.0);
    for (int k = 0; k < 2; k++) {
        vec2 gg = g * (1.0 + float(k) * 0.7) + float(k) * 3.7;
        vec2 id = floor(gg);
        for (int j = -1; j <= 1; j++) {
            vec2 cid = id + vec2(0.0, float(j));
            float h = hash12(cid), h2 = hash12(cid + 7.3), h3 = hash12(cid + 3.1);
            if (h < 0.45) continue;
            vec2 c = cid + vec2(0.2 + 0.6 * h2, 0.5 - t * (0.15 + 0.6 * h3 * h3) + 0.3 * h);
            float r = 0.12 + 0.2 * h3;
            vec2 q = gg - c; q.y *= 0.85 + 0.3 * h;
            float m = smoothstep(r, r * 0.75, length(q));
            if (m > o.z) o = vec3(-q / r * 0.035, m);
        }
    }
    return o;
}
void main() {
    vec2 uv = vUV;
    float dr = uPost2.x;
    vec3 dp = vec3(0.0);
    if (dr > 0.0) { dp = drops(uv, (1.0 - dr) * 3.0); uv += dp.xy * dp.z * dr; }
    /* near the camera, which side of the surface is this pixel on? */
    vec4 a = uInvVP * vec4(vUV * 2.0 - 1.0, -1.0, 1.0); vec3 pn = a.xyz / a.w;
    float wl = pn.y - waveH(pn.xz);
    float edge = fwidth(wl) * 1.5 + 1e-4;
    bool under = wl < 0.0;
    if (under) uv += vec2(sin(uv.y * 40.0 + uCam.w * 2.1), cos(uv.x * 34.0 + uCam.w * 1.7)) * 0.0012;
    vec3 c = texture(uScene, min(clamp(uv, 0.0, 1.0) * uRes.x, uRes.yz)).rgb;
    if (uPost2.z > 0.5) c += texture(uRays, uv).rgb;
    vec3 b = texture(uBloom1, uv).rgb * 0.6 + texture(uBloom2, uv).rgb * 0.8;
    c = (c + b * uPost.y) * uPost.x;
    if (dr > 0.0) c += vec3(1.0, 0.98, 0.95) * pow(dp.z, 6.0) * 0.08 * dr;
    /* the meniscus: a dark, light-bending line where the surface slices the lens */
    float men = 1.0 - smoothstep(0.0, edge * 3.0 + 0.004, abs(wl));
    c = mix(c, c * 0.25 + vec3(0.02, 0.05, 0.06), men * 0.85);
    c += vec3(0.6, 0.8, 0.9) * (1.0 - smoothstep(0.0, edge + 0.002, abs(wl - 0.012))) * 0.25;
    c = clamp((c * (2.51 * c + 0.03)) / (c * (2.43 * c + 0.59) + 0.14), 0.0, 1.0);
    float l = dot(c, vec3(0.299, 0.587, 0.114));
    if (under) {   /* the sea drains colour with depth */
        float dep = max(-pn.y, 0.0);
        c = mix(vec3(l), c, mix(0.82, 0.55, smoothstep(4.0, 35.0, dep)));
    }
    vec2 d = vUV - 0.5;
    float vig = dot(d, d) * uPost.z * (under ? 1.6 : 1.0);
    float danger = uMisc.y;
    if (danger > 0.0) {   /* short of breath: the world greys and narrows, pulsing with the heart */
        float beat = 0.5 + 0.5 * pow(abs(sin(uCam.w * 3.6)), 8.0);
        c = mix(c, vec3(l), danger * 0.6);
        vig += danger * (0.9 + 0.6 * beat) * dot(d, d) * 2.5;
    }
    c *= max(1.0 - vig, 0.0);
    c = mix(c, vec3(1.0), uPost2.w);
    c *= 1.0 - uPost.w;
    c = pow(max(c, 0.0), vec3(0.4545));
    oC = vec4(c + (ign(gl_FragCoord.xy) - 0.5) / 255.0, 1.0);
}
