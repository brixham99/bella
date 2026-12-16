layout(binding = 1) uniform sampler2DArray uAlb;
layout(binding = 2) uniform sampler2DArray uDet;
uniform ivec4 uL;   /* sand, shingle, rock, cliff */
uniform ivec4 uL2;  /* turf, beach */
in vec3 vP; in vec3 vN; in vec4 vW;
layout(location = 0) out vec4 oC;
void main() {
    vec3 N0 = normalize(vN);
    vec3 V = normalize(uCam.xyz - vP);
    float steep = smoothstep(0.82, 0.6, N0.y);
    vec2 uvf = vP.xz / 4.0;
    vec2 uvs = vec2(dot(vP.xz, normalize(vec2(-N0.z, N0.x) + 1e-4)), vP.y) / 5.0;
    vec4 a, d;
    float land = smoothstep(-0.4, 0.8, vP.y);
    int lf, ls;
    if (land < 0.5) { lf = vW.y > 0.5 ? uL.y : uL.x; ls = uL.z; }
    else { lf = vP.y > 3.5 + vW.z * 3.0 ? uL2.x : uL2.y; ls = uL.z; }
    vec4 af = texture(uAlb, vec3(uvf, float(lf))), df = texture(uDet, vec3(uvf, float(lf)));
    if (land < 0.5 && vW.y > 0.02 && vW.y < 0.98) {   /* blend sand and shingle across the boundary */
        int lo = lf == uL.x ? uL.y : uL.x; float m = lf == uL.x ? vW.y : 1.0 - vW.y;
        af = mix(af, texture(uAlb, vec3(uvf, float(lo))), m); df = mix(df, texture(uDet, vec3(uvf, float(lo))), m);
    }
    if (steep > 0.01 || vW.x > 0.01) {
        float r = max(steep, vW.x);
        /* triplanar on steep faces so cliffs don't smear */
        vec2 wx = abs(N0.xz) + 1e-3; wx /= (wx.x + wx.y);
        vec2 uvA = vP.zy / 6.0, uvB = vP.xy / 6.0;
        vec2 uvd = wx.x > wx.y ? uvA : uvB;
        vec4 at = texture(uAlb, vec3(uvA, float(ls))) * wx.x + texture(uAlb, vec3(uvB, float(ls))) * wx.y;
        vec4 as = mix(texture(uAlb, vec3(uvf, float(ls))), at, steep), ds = texture(uDet, vec3(mix(uvf, uvd, steep), float(ls)));
        if (land > 0.5) as.rgb = mix(vec3(dot(as.rgb, vec3(0.3, 0.59, 0.11))), as.rgb, 0.2);
        uvs = mix(uvs, uvd, steep);
        float k = smoothstep(0.35, 0.65, r + (as.r - 0.5) * 0.4);
        a = mix(af, as, k); d = mix(df, ds, k);
    } else { a = af; d = df; }
    vec3 alb = a.rgb * a.rgb;
    float patchy = texture(uNoise, vP.xz * 0.012).r;
    if (land < 0.5) alb *= mix(0.6, 0.95, patchy) * vec3(1.0, 0.9, 0.78);
    else if (steep > 0.3) {   /* weathered cliff: grey, streaked, lichen and thrift on the ledges */
        float streak = texture(uNoise, floor(vP.xz * 0.25 + vP.y * 0.4) * 0.071 + vec2(0.0, floor(vP.y * 0.7) * 0.13)).g;   /* blocky joints */
        alb *= vec3(0.6, 0.58, 0.55) * mix(0.75, 1.1, streak) * mix(0.7, 1.15, texture(uNoise, vec2(uvs.x * 0.9, vP.y * 0.07)).r);
        alb = mix(alb, vec3(0.16, 0.2, 0.08), smoothstep(0.55, 0.8, N0.y) * 0.7);
    }
    alb *= mix(vec3(1.0), vec3(0.55, 0.62, 0.45), vW.z * (1.0 - land));   /* dark weed film */
    if (vP.y > -0.3 && vP.y < 1.2) alb *= mix(1.0, 0.62, smoothstep(1.2, 0.2, vP.y));   /* wet line */
    float camd = length(uCam.xyz - vP);
    vec3 N = camd < 40.0 ? perturb(N0, vP, mix(uvf, uvs, steep), d.rg, (land < 0.5 ? 0.3 : 0.9) * smoothstep(40.0, 25.0, camd)) : N0;
    vec3 c = lightAt(vP, N, V, alb, a.a, 0.25, d.b, 0.0);
    c += sonarGlow(vP) * 0.6;
    oC = vec4(pathFog(c, vP), 1.0);
}
