layout(location = 0) in vec4 aP;    /* xyz, size (m) */
layout(location = 1) in vec4 aC;    /* rgb intensity, softness */
out vec4 vC;
uniform float uPx;
void main() {
    vec4 c = uVP * vec4(aP.xyz, 1.0);
    gl_Position = c;
    float px = aP.w * uPx / max(c.w, 0.05);
    gl_PointSize = clamp(px, 1.0, 96.0);
    float fade = clamp(px, 0.0, 1.0);
    float dist = length(aP.xyz - uCam.xyz);
    vec3 T = aP.y < 0.0 || uCam.y < 0.0 ? exp(-(uK.rgb * 0.5 + uWater.w) * dist * uK.w) : vec3(exp(-dist * uHor.w));
    vC = vec4(aC.rgb * fade * T, aC.a);
}
