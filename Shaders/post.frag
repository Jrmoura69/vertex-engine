#version 330 core

// Pos-processamento: bloom, exposicao, tonemap (ACES), correcao de cor,
// vinheta e gamma. Tambem copia a profundidade da cena para o destino
// (o editor desenha a grade e os gizmos depois, com teste de profundidade).
in vec2 vUV;
out vec4 FragColor;

uniform sampler2D uScene;      // luz em HDR; alpha 0 = fundo de cor solida
uniform sampler2D uBloom;
uniform sampler2D uDepth;
uniform int       uUseBloom;
uniform float     uBloomIntensity;
uniform float     uExposure;
uniform float     uContrast;
uniform float     uSaturation;
uniform vec3      uTint;
uniform float     uVignette;
uniform sampler2D uAO;            // oclusao de ambiente (SSAO)
uniform int       uUseAO;
uniform float     uAOIntensity;
uniform vec2      uAOTexel;

// SSAO borrado (4x4) e aplicado na luz da cena; o ceu fica de fora.
float AmbientOcclusion()
{
    float sum = 0.0;
    for (int x = -2; x < 2; ++x)
        for (int y = -2; y < 2; ++y)
            sum += texture(uAO, vUV + (vec2(x, y) + 0.5) * uAOTexel).r;
    return sum / 16.0;
}

vec3 ToneMapACES(vec3 x)
{
    const float a = 2.51;
    const float b = 0.03;
    const float c = 2.43;
    const float d = 0.59;
    const float e = 0.14;

    return clamp((x * (a * x + b)) / (x * (c * x + d) + e), 0.0, 1.0);
}

void main()
{
    vec4 scene = texture(uScene, vUV);
    vec3 hdr = scene.rgb;

    if (uUseAO == 1 && texture(uDepth, vUV).r < 0.99999)
        hdr *= pow(clamp(AmbientOcclusion(), 0.0, 1.0), clamp(uAOIntensity, 0.0, 3.0));

    if (uUseBloom == 1)
        hdr += texture(uBloom, vUV).rgb * uBloomIntensity;

    vec3 color = ToneMapACES(hdr * uExposure);
    color = pow(color, vec3(1.0 / 2.2));

    // Fundo de cor solida: aparece exatamente com a cor escolhida.
    color = mix(clamp(hdr, 0.0, 1.0), color, clamp(scene.a, 0.0, 1.0));

    // Correcao de cor.
    float luma = dot(color, vec3(0.2126, 0.7152, 0.0722));
    color = mix(vec3(luma), color, uSaturation);
    color = (color - 0.5) * uContrast + 0.5;
    color *= uTint;

    if (uVignette > 0.0)
    {
        vec2 p = vUV - 0.5;
        color *= 1.0 - uVignette * smoothstep(0.25, 0.75, length(p) * 1.4);
    }

    gl_FragDepth = texture(uDepth, vUV).r;
    FragColor = vec4(clamp(color, 0.0, 1.0), 1.0);
}
