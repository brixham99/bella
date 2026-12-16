in vec4 vC;
layout(location = 0) out vec4 oC;
void main() {
    vec2 q = gl_PointCoord * 2.0 - 1.0; float r = dot(q, q);
    if (r > 1.0) discard;
    float a = vC.a < 0.0 ? smoothstep(0.55, 0.9, r) * (1.0 - smoothstep(0.9, 1.0, r)) + 0.15 * (1.0 - r) + smoothstep(0.08, 0.0, dot(q + vec2(0.35, 0.35), q + vec2(0.35, 0.35))) * 1.5
                         : mix(exp(-r * 6.0), 1.0 - r, vC.a);
    oC = vec4(vC.rgb * a, 1.0);
}
