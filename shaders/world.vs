invariant gl_Position;
layout(location = 0) in vec3 aP;
layout(location = 1) in vec3 aN;
layout(location = 2) in vec2 aUV;
layout(location = 3) in vec4 aC;
layout(location = 4) in vec4 aM;
out vec3 vP; out vec3 vN; out vec2 vUV; out vec4 vC; flat out vec4 vM;
void main() {
    vec3 p = aP;
    float w = aM.z / 255.0;
    if (w > 0.0) {   /* kelp and weed lean and swing in the swell surge */
        float t = uCam.w;
        vec2 o = vec2(sin(t * 0.55 + p.x * 0.11 + p.y * 0.09) + 0.35 * sin(t * 1.3 + p.z * 0.4),
                      cos(t * 0.42 + p.z * 0.12 + p.y * 0.07) * 0.8 + 0.3 * sin(t * 1.1 + p.x * 0.5));
        p.xz += o * w * uMisc.w; p.y -= dot(o, o) * w * w * 0.25 * uMisc.w;
    }
    vP = p; vN = aN; vUV = aUV; vC = aC; vM = aM;
    gl_Position = uVP * vec4(p, 1.0);
}
