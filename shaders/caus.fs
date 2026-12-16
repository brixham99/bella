in vec2 vUV;
layout(location = 0) out vec4 oC;
/* tileable water caustic (after Dave Hoskins): period 2 pi, so the texture wraps */
void main() {
    vec2 p = vUV * 6.2831853 - 250.0;
    float t = uCam.w * 0.45 + 23.0;
    vec2 i = p; float c = 1.0; const float inten = 0.005;
    for (int n = 0; n < 4; n++) {
        float tt = t * (1.0 - (3.5 / float(n + 1)));
        i = p + vec2(cos(tt - i.x) + sin(tt + i.y), sin(tt - i.y) + cos(tt + i.x));
        c += 1.0 / length(vec2(p.x / (sin(i.x + tt) / inten), p.y / (cos(i.y + tt) / inten)));
    }
    c /= 4.0; c = 1.17 - pow(max(c, 0.0), 1.4);
    float v = clamp(pow(abs(c), 8.0) / 3.0, 0.0, 1.0);
    oC = vec4(v, v, v, 1.0);
}
