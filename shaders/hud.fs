layout(binding = 0) uniform sampler2D uFont;
in vec2 vUV; in vec4 vC;
layout(location = 0) out vec4 oC;
void main() {
    float a;
    if (vUV.x < -0.5) {           /* soft disc: uv.y carries the radius ratio */
        a = 1.0;
    } else if (vUV.x < 0.0) {
        vec2 q = vec2(-vUV.x - 0.25, vUV.y) * 4.0 - vec2(0.0, 0.0);
        a = 1.0;
    } else a = texture(uFont, vUV).r;
    oC = vec4(vC.rgb, vC.a * a);
}
