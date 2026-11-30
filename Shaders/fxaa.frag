#version 330 core

// FXAA (anti-serrilhado rapido, depois do tonemap). Versao simplificada
// do algoritmo de Timothy Lottes (NVIDIA).
in vec2 vUV;
out vec4 FragColor;

uniform sampler2D uImage;
uniform sampler2D uDepth;
uniform vec2      uTexel;

float Luma(vec3 c) { return dot(c, vec3(0.299, 0.587, 0.114)); }

void main()
{
    const float SPAN_MAX = 8.0;
    const float REDUCE_MUL = 1.0 / 8.0;
    const float REDUCE_MIN = 1.0 / 128.0;

    vec3 rgbNW = texture(uImage, vUV + vec2(-1.0, -1.0) * uTexel).rgb;
    vec3 rgbNE = texture(uImage, vUV + vec2( 1.0, -1.0) * uTexel).rgb;
    vec3 rgbSW = texture(uImage, vUV + vec2(-1.0,  1.0) * uTexel).rgb;
    vec3 rgbSE = texture(uImage, vUV + vec2( 1.0,  1.0) * uTexel).rgb;
    vec3 rgbM  = texture(uImage, vUV).rgb;

    float lumaNW = Luma(rgbNW);
    float lumaNE = Luma(rgbNE);
    float lumaSW = Luma(rgbSW);
    float lumaSE = Luma(rgbSE);
    float lumaM  = Luma(rgbM);

    float lumaMin = min(lumaM, min(min(lumaNW, lumaNE), min(lumaSW, lumaSE)));
    float lumaMax = max(lumaM, max(max(lumaNW, lumaNE), max(lumaSW, lumaSE)));

    vec2 dir;
    dir.x = -((lumaNW + lumaNE) - (lumaSW + lumaSE));
    dir.y =  ((lumaNW + lumaSW) - (lumaNE + lumaSE));

    float dirReduce = max((lumaNW + lumaNE + lumaSW + lumaSE) * 0.25 * REDUCE_MUL, REDUCE_MIN);
    float rcpDirMin = 1.0 / (min(abs(dir.x), abs(dir.y)) + dirReduce);
    dir = clamp(dir * rcpDirMin, vec2(-SPAN_MAX), vec2(SPAN_MAX)) * uTexel;

    vec3 rgbA = 0.5 * (texture(uImage, vUV + dir * (1.0 / 3.0 - 0.5)).rgb +
                       texture(uImage, vUV + dir * (2.0 / 3.0 - 0.5)).rgb);
    vec3 rgbB = rgbA * 0.5 + 0.25 * (texture(uImage, vUV + dir * -0.5).rgb +
                                     texture(uImage, vUV + dir * 0.5).rgb);
    float lumaB = Luma(rgbB);

    gl_FragDepth = texture(uDepth, vUV).r;
    FragColor = vec4((lumaB < lumaMin || lumaB > lumaMax) ? rgbA : rgbB, 1.0);
}
