#version 330 core

// Contorno da selecao: pixel FORA da silhueta, mas com algum vizinho DENTRO = borda.
in vec2 vUV;
uniform sampler2D uMask;
uniform vec2 uTexel;
uniform int uRadius;
uniform vec3 uColor;
out vec4 FragColor;
void main() {
    if (texture(uMask, vUV).r > 0.5) discard;
    float best = 0.0;
    for (int x = -uRadius; x <= uRadius; ++x)
    for (int y = -uRadius; y <= uRadius; ++y) {
        if (x * x + y * y > uRadius * uRadius + 1) continue;
        best = max(best, texture(uMask, vUV + vec2(x, y) * uTexel).r);
    }
    if (best < 0.5) discard;
    FragColor = vec4(uColor, 1.0);
}
