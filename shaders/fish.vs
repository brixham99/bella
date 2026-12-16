invariant gl_Position;
layout(location = 0) in vec3 aP;
layout(location = 1) in vec3 aN;
layout(location = 2) in vec2 aUV;
layout(location = 3) in vec4 iA;   /* xyz, yaw */
layout(location = 4) in vec4 iB;   /* pitch, length (m), swim phase, variety */
uniform vec4 uSp;  /* x species, y tail bend, z body-wave count */
out vec3 vP; out vec3 vN; out vec2 vUV; out vec2 vL; flat out float vVar;
void main() {
    vec3 p = aP, n = aN;
    int sp = int(uSp.x + 0.5);
    if (sp == 6) {   /* moon jelly: the bell pulses */
        float k = sin(iB.z);
        float y = clamp(p.y * 3.0, -1.0, 1.0);
        p.xz *= 1.0 + 0.16 * k * (0.5 + 0.5 * y); p.y *= 1.0 - 0.12 * k;
        if (aUV.y > 2.5) p.xz += vec2(sin(iB.z * 0.7 + p.y * 9.0), cos(iB.z * 0.6 + p.y * 8.0)) * 0.05 * -p.y;
    } else {
        float tw = clamp(0.75 - aUV.x, 0.0, 1.0);
        float ph = iB.z - aUV.x * uSp.z;
        p.x += sin(ph) * tw * tw * uSp.y;
        n.x -= cos(ph) * tw * uSp.y * uSp.z * 0.6 * sign(n.x + 1e-3) * 0.0;
    }
    vL = aP.xy;
    p *= iB.y;
    float cp = cos(iB.x), spi = sin(iB.x), cy = cos(iA.w), sy = sin(iA.w);
    p = vec3(p.x, p.y * cp + p.z * spi, -p.y * spi + p.z * cp);
    n = vec3(n.x, n.y * cp + n.z * spi, -n.y * spi + n.z * cp);
    p = vec3(p.x * cy + p.z * sy, p.y, -p.x * sy + p.z * cy);
    n = vec3(n.x * cy + n.z * sy, n.y, -n.x * sy + n.z * cy);
    vP = iA.xyz + p; vN = n; vUV = aUV; vVar = iB.w;
    gl_Position = uVP * vec4(vP, 1.0);
}
