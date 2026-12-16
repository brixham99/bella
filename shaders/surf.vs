invariant gl_Position;
layout(location = 0) in vec2 aXZ;
out vec3 vP; out float vFade;
void main() {
    vec3 p = vec3(uCam.x + aXZ.x, 0.0, uCam.z + aXZ.y);
    vFade = 1.0 - smoothstep(80.0, 300.0, length(aXZ));
    p.y = waveH(p.xz) * vFade;
    vP = p;
    gl_Position = uVP * vec4(p, 1.0);
}
