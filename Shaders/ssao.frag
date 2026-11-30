#version 330 core

// Oclusao de ambiente na tela (SSAO): para cada pixel, olha pontos em volta
// (meia esfera virada para fora da superficie) e conta quantos estao
// "dentro" de algo. Cantos e frestas escurecem. So usa a profundidade.
in vec2 vUV;
out vec4 FragColor;

uniform sampler2D uDepth;
uniform mat4      uProjection;
uniform mat4      uInverseProjection;
uniform vec2      uTexel;        // 1 / tamanho da profundidade
uniform float     uRadius;       // metros
uniform float     uFrame;

vec3 ViewPosition(vec2 uv)
{
    float depth = texture(uDepth, uv).r;
    vec4 clip = vec4(uv * 2.0 - 1.0, depth * 2.0 - 1.0, 1.0);
    vec4 view = uInverseProjection * clip;
    return view.xyz / view.w;
}

float Hash(vec2 p)
{
    return fract(sin(dot(p, vec2(12.9898, 78.233))) * 43758.5453);
}

void main()
{
    float depth = texture(uDepth, vUV).r;

    if (depth >= 0.99999)
    {
        FragColor = vec4(1.0);
        return;
    }

    vec3 p = ViewPosition(vUV);

    // Normal a partir dos vizinhos (o lado com menos diferenca: sem halo nas bordas).
    vec3 left = ViewPosition(vUV - vec2(uTexel.x, 0.0));
    vec3 right = ViewPosition(vUV + vec2(uTexel.x, 0.0));
    vec3 down = ViewPosition(vUV - vec2(0.0, uTexel.y));
    vec3 up = ViewPosition(vUV + vec2(0.0, uTexel.y));
    vec3 dx = abs(right.z - p.z) < abs(p.z - left.z) ? right - p : p - left;
    vec3 dy = abs(up.z - p.z) < abs(p.z - down.z) ? up - p : p - down;
    vec3 n = normalize(cross(dx, dy));
    if (dot(n, p) > 0.0) n = -n;

    // Base girada por pixel (ruido) para espalhar as amostras.
    float a = Hash(gl_FragCoord.xy) * 6.2831853;
    vec3 randomVec = vec3(cos(a), sin(a), 0.0);
    vec3 t = normalize(randomVec - n * dot(randomVec, n));
    vec3 b = cross(n, t);
    mat3 tbn = mat3(t, b, n);

    // Raio menor perto da camera nao, maior longe: em metros mesmo.
    float radius = uRadius;
    const int Samples = 12;
    float occlusion = 0.0;

    for (int i = 0; i < Samples; ++i)
    {
        float fi = float(i);
        // Pontos espalhados na meia esfera, mais perto do centro.
        float h1 = Hash(vec2(fi * 7.13, fi * 3.71 + 1.0));
        float h2 = Hash(vec2(fi * 1.97 + 5.0, fi * 9.31));
        float h3 = Hash(vec2(fi * 4.21 + 2.0, fi * 0.73 + 3.0));
        vec3 s = normalize(vec3(h1 * 2.0 - 1.0, h2 * 2.0 - 1.0, h3 * 0.85 + 0.15));
        float scale = (fi + 1.0) / float(Samples);
        s *= mix(0.15, 1.0, scale * scale);

        vec3 samplePoint = p + tbn * s * radius;
        vec4 offset = uProjection * vec4(samplePoint, 1.0);
        offset.xy = offset.xy / offset.w * 0.5 + 0.5;

        if (offset.x < 0.0 || offset.x > 1.0 || offset.y < 0.0 || offset.y > 1.0) continue;

        float sceneZ = ViewPosition(offset.xy).z;
        float range = smoothstep(0.0, 1.0, radius / max(abs(p.z - sceneZ), 0.0001));
        occlusion += (sceneZ >= samplePoint.z + 0.02 * radius ? 1.0 : 0.0) * range;
    }

    float ao = 1.0 - occlusion / float(Samples);
    FragColor = vec4(ao, ao, ao, 1.0);
}
