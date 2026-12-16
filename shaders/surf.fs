in vec3 vP; in float vFade;
layout(location = 0) out vec4 oC;
vec2 ripple(vec2 p) {
    float t = uCam.w;
    return (texture(uNoise, p * 0.045 + vec2(t * 0.012, t * 0.005)).ba - 0.5) * 0.9
         + (texture(uNoise, p * 0.11 - vec2(t * 0.009, -t * 0.016)).ba - 0.5) * 0.5;
}
void main() {
    float dist = length(vP - uCam.xyz);
    vec2 g = waveG(vP.xz) * vFade + ripple(vP.xz) * (1.0 - smoothstep(25.0, 90.0, dist));
    vec3 N = normalize(vec3(-g.x, 1.0, -g.y));
    vec3 I = (vP - uCam.xyz) / dist;
    if (gl_FrontFacing) {   /* from above: sky mirror, sun glitter, the sea below shows through */
        float cosi = clamp(dot(-I, N), 0.0, 1.0);
        float F = 0.02 + 0.98 * pow(1.0 - cosi, 5.0);
        vec3 R = reflect(I, N); R.y = abs(R.y);
        vec3 refl = skyCol(R) + uSunCol.rgb * (pow(max(dot(R, uSun.xyz), 0.0), 1200.0) * 80.0 + pow(max(dot(R, uSun.xyz), 0.0), 90.0) * 1.2);
        float haze = 1.0 - exp(-dist * uHor.w);
        vec3 up = inscatter(3.0) * 0.18 * (1.0 - F);   /* light scattered up out of the water */
        vec3 col = mix(refl * F + up, uHor.rgb * (0.7 + 0.3 * uSunCol.w), haze);
        oC = vec4(col, (1.0 - F) * (1.0 - haze) * 0.94);
    } else {                /* from below: Snell's window, total internal reflection outside it */
        vec3 Nu = normalize(vec3(-g.x * 0.4, 1.0, -g.y * 0.4));
        vec3 Nd = -Nu;
        vec3 T = refract(I, Nd, 1.333);
        float depth = max(-uCam.y, 0.0);
        vec3 tir = inscatter(depth + 5.0) * 0.75;
        vec3 col;
        if (dot(T, T) < 1e-4) col = tir;
        else {
            float ct = clamp(dot(T, Nu), 0.0, 1.0);
            float F = 0.02 + 0.98 * pow(1.0 - ct, 5.0);
            vec3 sky = skyCol(T) * 1.1 + sunDisc(T) * 0.6 + uSunCol.rgb * pow(max(dot(T, uSun.xyz), 0.0), 250.0) * 25.0;
            col = mix(sky, tir, F);
        }
        col = pathFog(col, vP);
        oC = vec4(col, 0.0);
    }
}
