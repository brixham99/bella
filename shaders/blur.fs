in vec2 vUV;
layout(binding = 0) uniform sampler2D uSrc;
uniform vec2 uDir;
layout(location = 0) out vec4 oC;
void main() {
    vec2 t = uDir / vec2(textureSize(uSrc, 0));
    vec3 c = texture(uSrc, vUV).rgb * 0.227;
    c += (texture(uSrc, vUV + t * 1.385).rgb + texture(uSrc, vUV - t * 1.385).rgb) * 0.316;
    c += (texture(uSrc, vUV + t * 3.231).rgb + texture(uSrc, vUV - t * 3.231).rgb) * 0.07;
    oC = vec4(c, 1.0);
}
