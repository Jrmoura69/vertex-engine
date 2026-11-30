#version 330 core

// Bloom, descida: reduz a imagem pela metade com um filtro de 13 amostras.
// No primeiro passo so passa o que e mais claro que o limite.
in vec2 vUV;
out vec4 FragColor;

uniform sampler2D uSource;
uniform vec2      uTexel;      // 1 / tamanho da fonte
uniform int       uFirstPass;
uniform float     uThreshold;

vec3 Prefilter(vec3 c)
{
    float brightness = max(c.r, max(c.g, c.b));
    float knee = uThreshold * 0.5;
    float soft = clamp(brightness - uThreshold + knee, 0.0, 2.0 * knee);
    soft = soft * soft / (4.0 * knee + 0.00001);
    float contribution = max(soft, brightness - uThreshold) / max(brightness, 0.00001);
    return c * contribution;
}

void main()
{
    vec2 t = uTexel;
    vec3 a = texture(uSource, vUV + t * vec2(-2.0,  2.0)).rgb;
    vec3 b = texture(uSource, vUV + t * vec2( 0.0,  2.0)).rgb;
    vec3 c = texture(uSource, vUV + t * vec2( 2.0,  2.0)).rgb;
    vec3 d = texture(uSource, vUV + t * vec2(-2.0,  0.0)).rgb;
    vec3 e = texture(uSource, vUV).rgb;
    vec3 f = texture(uSource, vUV + t * vec2( 2.0,  0.0)).rgb;
    vec3 g = texture(uSource, vUV + t * vec2(-2.0, -2.0)).rgb;
    vec3 h = texture(uSource, vUV + t * vec2( 0.0, -2.0)).rgb;
    vec3 i = texture(uSource, vUV + t * vec2( 2.0, -2.0)).rgb;
    vec3 j = texture(uSource, vUV + t * vec2(-1.0,  1.0)).rgb;
    vec3 k = texture(uSource, vUV + t * vec2( 1.0,  1.0)).rgb;
    vec3 l = texture(uSource, vUV + t * vec2(-1.0, -1.0)).rgb;
    vec3 m = texture(uSource, vUV + t * vec2( 1.0, -1.0)).rgb;

    vec3 color = e * 0.125 + (a + c + g + i) * 0.03125 + (b + d + f + h) * 0.0625 + (j + k + l + m) * 0.125;

    if (uFirstPass == 1)
    {
        // Evita pixels isolados muito fortes "piscando".
        color = min(Prefilter(color), vec3(64.0));
    }

    FragColor = vec4(color, 1.0);
}
