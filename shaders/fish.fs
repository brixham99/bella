uniform vec4 uSp;
in vec3 vP; in vec3 vN; in vec2 vUV; in vec2 vL; flat in float vVar;
layout(location = 0) out vec4 oC;
float hs(vec2 p) { return hash12(floor(p)); }
void main() {
    int sp = int(uSp.x + 0.5);
    vec3 N = normalize(vN); if (!gl_FrontFacing) N = -N;
    vec3 V = normalize(uCam.xyz - vP);
    float u = vUV.x, v = vUV.y;   /* u: 0 tail .. 1 snout; v: 0 belly .. 1 back; v 2 = fin, 3 = eye */
    if (sp == 6) {   /* moon jelly: glassy bell, four violet rings, fringe */
        float rim = pow(clamp(1.0 - abs(dot(N, V)), 0.0, 1.0), 2.0);
        vec3 c = vec3(0.55, 0.62, 0.75) * (0.15 + rim * 0.9);
        if (v > 3.5) c = vec3(0.75, 0.45, 0.85) * 0.9;
        else if (v > 2.5) c = vec3(0.6, 0.62, 0.7) * 0.5;
        float d = max(-vP.y, 0.0);
        vec3 lit = c * (inscatter(d) * 3.0 + uSunCol.rgb * exp(-uK.rgb * d) * 0.35);
        float a = clamp(0.18 + rim * 0.5 + (v > 3.5 ? 0.35 : 0.0), 0.0, 0.8);
        vec3 f = pathFog(lit, vP);
        vec3 T = exp(-(uK.rgb * 0.5 + uWater.w) * length(vP - uCam.xyz) * uK.w);
        oC = vec4(f * a, a * dot(T, vec3(0.333))); return;
    }
    vec3 back, flank, belly, finc = vec3(0.5); float spec = 1.2, rough = 0.25;
    vec3 col;
    float lat = vL.x;
    if (v > 2.5) {   /* eye */
        float r = length(vUV - vec2(0.0, 3.0));
        col = vec3(0.0); spec = 3.0; rough = 0.05;
        if (sp == 0 || sp == 1) col = vec3(0.0);
    } else if (sp == 0) {   /* Atlantic mackerel: tiger bars on a green-blue back, pearly flanks */
        back = vec3(0.07, 0.36, 0.36); flank = vec3(0.62, 0.7, 0.68); belly = vec3(0.92, 0.92, 0.9);
        col = mix(belly, flank, smoothstep(0.2, 0.45, v));
        float upper = smoothstep(0.56, 0.64, v);
        float bars = smoothstep(0.15, -0.15, sin(u * 62.0 + sin(v * 22.0 + u * 11.0) * 2.2 + vVar * 6.0));
        col = mix(col, mix(back * 1.5, vec3(0.008, 0.02, 0.025), bars * smoothstep(0.92, 0.75, u)), upper);
        col = mix(col, back, smoothstep(0.88, 0.98, u) * upper);
        finc = vec3(0.32, 0.36, 0.36); spec = 1.8; rough = 0.16;
    } else if (sp == 1) {   /* Atlantic herring: dark blue back, mirror-silver sides */
        back = vec3(0.05, 0.16, 0.3); flank = vec3(0.78, 0.8, 0.84); belly = vec3(0.95);
        col = mix(belly, flank, smoothstep(0.2, 0.4, v));
        col = mix(col, back, smoothstep(0.7, 0.8, v));
        col += vec3(0.08, 0.06, 0.12) * smoothstep(0.55, 0.68, v) * smoothstep(0.78, 0.68, v);
        finc = vec3(0.4, 0.45, 0.5); spec = 2.4; rough = 0.12;
    } else if (sp == 2) {   /* European sea bass: pewter back, silver flanks, dark gill-cover spot */
        back = vec3(0.17, 0.21, 0.25); flank = vec3(0.6, 0.62, 0.64); belly = vec3(0.92, 0.92, 0.9);
        col = mix(belly, flank, smoothstep(0.2, 0.42, v));
        col = mix(col, back, smoothstep(0.62, 0.82, v));
        col *= 1.0 - 0.5 * smoothstep(0.012, 0.006, abs(v - 0.62 - 0.05 * u));   /* lateral line */
        col = mix(col, vec3(0.05), smoothstep(0.045, 0.03, length(vec2((u - 0.79) * 1.3, v - 0.66))));
        finc = vec3(0.28, 0.3, 0.32); spec = 1.6; rough = 0.2;
    } else if (sp == 3) {   /* pollack: bronze-olive, the dark lateral line arching over the pectoral fin */
        back = vec3(0.2, 0.19, 0.09); flank = vec3(0.55, 0.46, 0.26); belly = vec3(0.8, 0.77, 0.66);
        col = mix(belly, flank, smoothstep(0.2, 0.45, v));
        col = mix(col, back, smoothstep(0.6, 0.85, v));
        col *= 0.85 + 0.3 * hs(vec2(u * 40.0, v * 14.0) + vVar * 9.0);
        float ll = 0.6 + 0.16 * smoothstep(0.45, 0.78, u) * smoothstep(0.95, 0.78, u);
        col *= 1.0 - 0.65 * smoothstep(0.016, 0.006, abs(v - ll));
        finc = vec3(0.3, 0.27, 0.15); spec = 0.9; rough = 0.3;
    } else if (sp == 4) {   /* cuckoo wrasse (male): flame orange, electric-blue head and stripes */
        vec3 orng = vec3(0.95, 0.4, 0.07), blue = vec3(0.12, 0.38, 1.0);
        col = orng;
        float s1 = smoothstep(0.035, 0.015, abs(v - 0.72 + 0.06 * u)) * smoothstep(0.2, 0.45, u);
        float s2 = smoothstep(0.03, 0.012, abs(v - 0.5)) * smoothstep(0.55, 0.75, u);
        float head = smoothstep(0.8, 0.86, u) * smoothstep(0.3, 0.5, v);
        col = mix(col, blue, clamp(s1 + s2 + head, 0.0, 1.0));
        col = mix(col, blue * 0.8, smoothstep(0.88, 0.95, v));
        col = mix(col, vec3(1.0, 0.75, 0.5), smoothstep(0.25, 0.05, v) * 0.6);
        finc = mix(orng, blue, 0.4); spec = 0.9; rough = 0.3;
    } else {   /* ballan wrasse: green-brown, a net of pale spots, thick lips */
        vec3 g = mix(vec3(0.18, 0.3, 0.12), vec3(0.45, 0.28, 0.12), vVar);
        col = mix(g * 1.6 + vec3(0.25, 0.15, 0.02), g, smoothstep(0.15, 0.5, v));
        vec2 q = vec2(u * 26.0, v * 9.0); vec2 f = fract(q) - 0.5;
        float spot = smoothstep(0.3, 0.18, length(f)) * step(0.35, hs(q + vVar * 5.0));
        col = mix(col, vec3(0.75, 0.82, 0.6), spot * 0.55 * smoothstep(0.05, 0.3, v));
        finc = g * 1.2; spec = 0.7; rough = 0.35;
    }
    float alpha = 1.0, trans = 0.0;
    if (v > 1.5 && v < 2.5) { col = finc; spec *= 0.5; trans = 0.6; }
    if (v < 1.5 && u > 0.78 && u < 0.8) col *= 0.6;   /* gill cover */
    vec3 alb = col * col * (0.85 + 0.3 * vVar);
    vec3 c = lightAt(vP, N, V, alb, rough, spec, 1.0, trans);
    if (v < 1.5) {   /* silvery fish flash as they turn: a broad mirror lobe toward the light */
        vec3 R = reflect(-V, N), L = vP.y < 0.0 ? sunWater() : uSun.xyz;
        float d = max(-vP.y, 0.0);
        c += alb * (inscatter(d) * 2.5 * pow(max(R.y, 0.0), 2.0) + uSunCol.rgb * exp(-uK.rgb * d) * pow(max(dot(R, L), 0.0), 12.0) * 2.0) * spec * 0.6;
    }
    { float d = max(-vP.y, 0.0); c += alb * inscatter(min(d, 12.0) * 0.35) * (1.0 + 0.6 * max(N.y, 0.0)); }   /* keep species readable at depth */
    c += sonarGlow(vP) * 1.5;
    oC = vec4(pathFog(c, vP), 1.0);
}
