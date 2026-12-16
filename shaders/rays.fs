in vec2 vUV;
layout(binding = 0) uniform sampler2D uDepth;
layout(location = 0) out vec4 oC;
float ign(vec2 p) { return fract(52.9829189 * fract(dot(p, vec2(0.06711056, 0.00583715)))); }
void main() {
    float z = texture(uDepth, min(vUV * uRes.x, uRes.yz)).r;
    vec4 a = uInvVP * vec4(vUV * 2.0 - 1.0, -1.0, 1.0), b = uInvVP * vec4(vUV * 2.0 - 1.0, z * 2.0 - 1.0, 1.0);
    vec3 C = a.xyz / a.w, P = b.xyz / b.w;
    vec3 d = P - C; float len = length(d); d /= len;
    float tmax = min(len, 42.0);
    vec3 L = sunWater();
    float t = uCam.w, acc = 0.0, j = ign(gl_FragCoord.xy + fract(t * 7.0) * 61.0);
    const int NS = 12;
    for (int i = 0; i < NS; i++) {
        float s = (float(i) + j) / float(NS) * tmax;
        vec3 S = C + d * s;
        if (S.y > -0.2) continue;
        float dep = -S.y;
        vec2 q = S.xz + L.xz / L.y * dep;   /* where this light came through the surface */
        float n = textureLod(uCaus, q * 0.035, 3.5).r * 0.6 + textureLod(uNoise, q * 0.02 + vec2(t * 0.004, t * 0.003), 1.0).r * 0.6;
        float shaft = pow(smoothstep(0.25, 0.85, n), 2.0);
        acc += shaft * exp(-dep * 0.07) * exp(-s * 0.035) * smoothstep(0.2, 2.0, dep);
    }
    acc *= tmax / float(NS);
    float phase = 0.4 + 0.6 * pow(max(dot(d, L), 0.0), 3.0);
    vec3 col = uSunCol.rgb * vec3(0.45, 0.85, 0.95) * acc * phase * 0.05;
    oC = vec4(col, 1.0);
}
