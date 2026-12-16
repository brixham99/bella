in vec2 vUV;
layout(location = 0) out vec4 oC;
void main() {
    vec4 a = uInvVP * vec4(vUV * 2.0 - 1.0, -1.0, 1.0), b = uInvVP * vec4(vUV * 2.0 - 1.0, 1.0, 1.0);
    vec3 pn = a.xyz / a.w, d = normalize(b.xyz / b.w - pn);
    vec3 c;
    if (pn.y < waveH(pn.xz)) {   /* under water: the blue, brighter toward the surface, darker below */
        float depth = max(-pn.y, 0.0);
        c = inscatter(max(depth * 0.5 - d.y * 18.0, 0.0)) * (0.9 + 0.25 * max(d.y, 0.0));
    } else if (d.y >= -0.002) c = skyCol(d) + sunDisc(d);
    else c = mix(uHor.rgb * 0.55, inscatter(10.0), 0.6);
    oC = vec4(c, 1.0);
}
