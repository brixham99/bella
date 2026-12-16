layout(binding = 1) uniform sampler2DArray uAlb;
layout(binding = 2) uniform sampler2DArray uDet;
in vec3 vP; in vec3 vN; in vec2 vUV; in vec4 vC; flat in vec4 vM;
layout(location = 0) out vec4 oC;
void main() {
    int mat = int(vM.y + 0.5);
    vec4 a = texture(uAlb, vec3(vUV, vM.x));
    vec3 tint = vC.rgb * vC.rgb;
    if (mat == 2) {      /* emissive: the lighthouse lamp, cottage windows */
        vec3 c = tint * vM.w / 255.0 * 6.0;
        oC = vec4(pathFog(c, vP), 1.0); return;
    }
    bool card = mat == 1;
    if (card && a.a < 0.5) discard;
    vec3 N = normalize(vN);
    if (!gl_FrontFacing) N = -N;
    vec3 V = normalize(uCam.xyz - vP);
    vec4 d = texture(uDet, vec3(vUV, vM.x));
    vec3 alb = a.rgb * a.rgb * tint;
    float rough = card ? 0.55 : a.a, ao = d.b, trans = 0.0, spec = 0.25;
    if (mat != 5) N = perturb(N, vP, vUV, d.rg, card ? 0.35 : (mat == 4 ? 0.25 : (vP.y > -0.5 ? 0.45 : 0.9)));
    if (mat == 4) { rough = 0.22; spec = 1.4; ao = mix(0.75, 1.0, ao); }        /* wet dolphin skin */
    else if (mat == 1) { trans = 0.8; spec = 0.5; rough = 0.35; ao = mix(0.6, 1.0, ao); }
    else if (mat == 5) { rough = 0.05; spec = 3.0; alb = vec3(0.01); }
    if (mat == 0 && int(vM.x + 0.5) == 6) { rough = 0.5; }
    if (mat == 0 && int(vM.x + 0.5) == 2 && vP.y > -0.5) {   /* dry granite above the tide: grey, lichen-flecked, sea-wet at the foot */
        vec3 ab = texture(uAlb, vec3(vUV, vM.x), 3.0).rgb;   /* broad tone only: no pale flecks */
        float l = dot(mix(ab, a.rgb, 0.35), vec3(0.3, 0.59, 0.11));
        alb = vec3(l * l) * vec3(1.9, 1.8, 1.65) * tint;
        alb = mix(alb, vec3(0.32, 0.3, 0.16), smoothstep(0.62, 0.75, texture(uNoise, vP.xz * 0.21 + vP.y * 0.13).r) * smoothstep(1.5, 4.0, vP.y) * 0.6);
        alb *= mix(0.6, 1.0, smoothstep(0.0, 1.6, vP.y));
    }
    vec3 c = lightAt(vP, N, V, alb, rough, spec, ao, trans);
    if (mat == 5) {   /* the eye catches the light */
        vec3 R = reflect(-V, N);
        c += uSunCol.rgb * pow(max(dot(R, normalize(uSun.xyz + vec3(0.0, 1.0, 0.0))), 0.0), 60.0) * 1.5 + inscatter(2.0) * 0.6;
    }
    if (mat == 4) {   /* a soft rim of water-light on the dolphins, and a lift so they stay readable in the deep */
        float rim = pow(clamp(1.0 - dot(N, V), 0.0, 1.0), 3.0);
        c += rim * (vP.y < 0.0 ? inscatter(max(-vP.y, 0.0) * 0.4) * 1.6 : uSky.rgb * 0.5) * 0.8;
        if (vP.y < 0.0) c += alb * inscatter(min(max(-vP.y, 0.0), 10.0) * 0.35) * (0.8 + 0.6 * max(N.y, 0.0));
    }
    c += sonarGlow(vP) * (0.3 + dot(alb, vec3(1.0)));
    oC = vec4(pathFog(c, vP), 1.0);
}
