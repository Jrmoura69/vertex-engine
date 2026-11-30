#version 330 core

in vec3 vNormal;
in vec3 vColor;
in vec3 vWorldPosition;
in vec2 vTexCoord;
in vec4 vLightSpacePosition;

out vec4 FragColor;

// A saida e a luz "de verdade" (HDR, pode passar de 1). O pos-processamento
// (post.frag) faz bloom, ajusta a exposicao e converte para a tela.

// ============================================================
// MATERIAL
// ============================================================

uniform vec3  uBaseColor;
uniform float uMetallic;
uniform float uRoughness;

uniform sampler2D uTexture;
uniform int       uUseTexture;

uniform sampler2D uNormalMap;        // relevo (tangente, padrao OpenGL)
uniform int       uUseNormalMap;
uniform float     uNormalStrength;

uniform sampler2D uMetalRoughMap;    // verde = aspereza, azul = metal (glTF)
uniform int       uUseMetalRoughMap;

uniform sampler2D uEmissionMap;
uniform int       uUseEmissionMap;
uniform vec3      uEmission;         // cor * forca (linear)

uniform float uOpacity;
uniform int   uAlphaMode;            // 0 solido, 1 recorte, 2 translucido
uniform float uAlphaCutoff;
uniform int   uDoubleSided;
uniform vec2  uUVScale;            // repeticao das texturas

// Terreno pintado: ate 4 texturas misturadas pelo mapa de pintura (RGBA).
uniform int            uTerrainLayerCount;   // 0 = nao e terreno pintado
uniform sampler2D      uTerrainSplat0;       // pesos das camadas 1-4
uniform sampler2D      uTerrainSplat1;       // pesos das camadas 5-8
uniform float          uTerrainSplatRes;     // pontos por lado
uniform sampler2DArray uTerrainAlbedo;       // cor de cada camada (pilha)
uniform sampler2DArray uTerrainNormals;      // relevo de cada camada
uniform int            uTerrainHasTexture[8];
uniform int            uTerrainHasNormal[8];
uniform float          uTerrainNormalStrength[8];
uniform vec3           uTerrainTint[8];
uniform float          uTerrainRepeat[8];    // vezes que a textura repete no terreno
uniform float          uTerrainHeightBlend;  // 0 esfumaca; 1 a textura "mais alta" aparece nas frestas
uniform int            uTerrainAntiTiling;   // quebra a repeticao de longe

// Agua
uniform int       uWater;
uniform int       uWaterHasDepth;
uniform sampler2D uWaterDepth;          // profundidade dos solidos (copia)
uniform vec3      uWaterShallow;
uniform vec3      uWaterDeep;
uniform float     uWaterClarity;        // metros que se enxerga
uniform float     uWaveHeight;
uniform float     uWaveScale;
uniform float     uWaveSpeed;
uniform float     uWaterReflection;
uniform float     uWaterFoam;
uniform float     uTime;
uniform vec2      uScreenSize;
uniform vec2      uCameraClip;          // perto, longe

// ============================================================
// CAMERA / LUZES
// ============================================================

uniform vec3 uCameraPosition;

// Direcao em que os raios VIAJAM (da luz para a cena).
uniform vec3  uLightDirection;
uniform vec3  uLightColor;
uniform float uLightIntensity;

uniform vec3 uAmbientColor;

// Luzes pontuais e spots (objetos com Luz). Ate 8 por vez: as mais
// perto da camera.
#define MAX_LIGHTS 8
uniform int   uLightCount;
uniform vec3  uLightPositions[MAX_LIGHTS];
uniform vec3  uLightColors[MAX_LIGHTS];      // cor * intensidade
uniform float uLightRanges[MAX_LIGHTS];
uniform vec3  uLightDirections[MAX_LIGHTS];  // para onde o spot aponta
uniform vec2  uLightCones[MAX_LIGHTS];       // cos(angulo interno), cos(externo); x = -2 = luz pontual
uniform int   uLightShadows[MAX_LIGHTS];     // -1 sem sombra; 0-3 mapa de spot; 4-5 mapa de lampada

// Sombras das luzes locais: ate 4 spots e 2 lampadas (cubo) por vez.
uniform mat4        uSpotShadowMatrices[4];
uniform sampler2D   uSpotShadow0;
uniform sampler2D   uSpotShadow1;
// Celulares com 16 texturas por shader (VERTEX_FEW_TEXTURES, definido pelo
// backend OpenGL ES): sombra so nas 2 primeiras lanternas e nas 2 primeiras
// faixas do sol; lampadas sem sombra.
#ifndef VERTEX_FEW_TEXTURES
uniform sampler2D   uSpotShadow2;
uniform sampler2D   uSpotShadow3;
uniform samplerCube uPointShadow0;
uniform samplerCube uPointShadow1;
#endif
uniform float       uSpotShadowSize;

// ============================================================
// SOMBRA DO SOL
// ============================================================

uniform sampler2D uShadowMap;
uniform int       uUseShadowMap;
uniform float     uShadowMapSize;

// Cascatas (sombra que segue a camera): 0 = desligado.
uniform int       uCascadeCount;
uniform mat4      uCascadeMatrices[3];
uniform vec3      uCascadeSplits;    // distancia (m) onde cada faixa termina
uniform vec3      uCascadeTexel;     // tamanho de um texel no mundo, por faixa
uniform sampler2D uCascade1;
#ifndef VERTEX_FEW_TEXTURES
uniform sampler2D uCascade2;
#endif

// ============================================================
// CEU (reflexos) E NEVOA
// ============================================================

uniform int       uSkyMode;          // 0 cor, 1 gradiente, 2 foto 360
uniform int       uSkyReflections;
uniform vec3      uSkyTop;           // linear
uniform vec3      uSkyHorizon;
uniform vec3      uSkyGround;
uniform sampler2D uSkyTexture;
uniform float     uSkyIntensity;
uniform float     uSkyRotation;      // radianos
uniform float     uSkyMaxLod;

// Iluminacao indireta: luz ambiente do ceu (ou de uma sonda de luz) em
// harmonicos esfericos, e o reflexo guardado pela sonda (cubo).
uniform int         uUseSH;
uniform vec3        uSH[9];
uniform int         uUseProbeCube;
uniform samplerCube uProbeCube;
uniform float       uProbeMaxLod;

// Impostor (LOD da folhagem): foto da planta; a normal vem de outra imagem.
uniform int       uImpostor;
uniform sampler2D uImpostorNormal;

uniform int   uFogEnabled;
uniform vec3  uFogColor;             // linear
uniform float uFogStart;
uniform float uFogEnd;

const float PI = 3.14159265359;

// ============================================================
// CEU
// ============================================================

vec3 GradientSky(vec3 d, float blur)
{
    float y = d.y;
    vec3 up = mix(uSkyHorizon, uSkyTop, pow(clamp(y, 0.0, 1.0), 0.55));
    vec3 down = mix(uSkyHorizon, uSkyGround, pow(clamp(-y, 0.0, 1.0), 0.35));
    float edge = 0.02 + blur * 0.5;

    return mix(down, up, smoothstep(-edge, edge, y));
}

vec2 EquirectUV(vec3 d)
{
    float u = atan(d.z, d.x) / (2.0 * PI) + 0.5 + uSkyRotation / (2.0 * PI);
    float v = 1.0 - acos(clamp(d.y, -1.0, 1.0)) / PI;
    return vec2(u, v);
}

// Cor do ceu numa direcao. blur 0 = nitido (espelho), 1 = so a media.
vec3 SkyColor(vec3 d, float blur)
{
    if (uSkyMode == 2)
        return textureLod(uSkyTexture, EquirectUV(d), blur * uSkyMaxLod).rgb * uSkyIntensity;

    return GradientSky(d, blur) * uSkyIntensity;
}

vec3 EvaluateSH(vec3 n)
{
    vec3 c = uSH[0] * 0.282095 + uSH[1] * (0.488603 * n.y) + uSH[2] * (0.488603 * n.z) + uSH[3] * (0.488603 * n.x) +
             uSH[4] * (1.092548 * n.x * n.y) + uSH[5] * (1.092548 * n.y * n.z) + uSH[6] * (0.315392 * (3.0 * n.z * n.z - 1.0)) +
             uSH[7] * (1.092548 * n.x * n.z) + uSH[8] * (0.546274 * (n.x * n.x - n.y * n.y));
    return max(c, vec3(0.0));
}

// ============================================================
// PBR (Cook-Torrance)
// ============================================================

vec3 FresnelSchlick(float cosTheta, vec3 F0)
{
    return F0 + (1.0 - F0) * pow(clamp(1.0 - cosTheta, 0.0, 1.0), 5.0);
}

// Fresnel para luz ambiente: superficies asperas refletem menos.
vec3 FresnelSchlickRoughness(float cosTheta, vec3 F0, float roughness)
{
    return F0 + (max(vec3(1.0 - roughness), F0) - F0) *
           pow(clamp(1.0 - cosTheta, 0.0, 1.0), 5.0);
}

float DistributionGGX(vec3 N, vec3 H, float roughness)
{
    float a = roughness * roughness;
    float a2 = a * a;
    float NdotH = max(dot(N, H), 0.0);
    float denominator = NdotH * NdotH * (a2 - 1.0) + 1.0;

    return a2 / max(PI * denominator * denominator, 0.000001);
}

float GeometrySchlickGGX(float NdotV, float roughness)
{
    float r = roughness + 1.0;
    float k = (r * r) / 8.0;

    return NdotV / max(NdotV * (1.0 - k) + k, 0.000001);
}

float GeometrySmith(float NdotV, float NdotL, float roughness)
{
    return GeometrySchlickGGX(NdotV, roughness) *
           GeometrySchlickGGX(NdotL, roughness);
}

// ============================================================
// SOMBRAS DAS LUZES LOCAIS
// ============================================================

float SampleSpot(int slot, vec2 uv)
{
    if (slot == 0) return texture(uSpotShadow0, uv).r;
#ifdef VERTEX_FEW_TEXTURES
    return slot == 1 ? texture(uSpotShadow1, uv).r : 1.0;
#else
    if (slot == 1) return texture(uSpotShadow1, uv).r;
    if (slot == 2) return texture(uSpotShadow2, uv).r;
    return texture(uSpotShadow3, uv).r;
#endif
}

float SpotShadow(int slot, vec3 N, vec3 L)
{
    // Empurra para fora da superficie (evita "acne"), mais longe da luz = mais.
    vec4 probe = uSpotShadowMatrices[slot] * vec4(vWorldPosition, 1.0);
    float offset = 0.02 + max(probe.w, 0.0) * 0.003 * (1.0 + 2.0 * (1.0 - max(dot(N, L), 0.0)));
    vec4 p = uSpotShadowMatrices[slot] * vec4(vWorldPosition + N * offset, 1.0);

    if (p.w <= 0.0)
        return 0.0;

    vec3 c = p.xyz / p.w * 0.5 + 0.5;

    if (c.z > 1.0 || c.x < 0.0 || c.x > 1.0 || c.y < 0.0 || c.y > 1.0)
        return 0.0;

    float bias = max(0.0008 * (1.0 - max(dot(N, L), 0.0)), 0.0002);
    float texel = 1.0 / max(uSpotShadowSize, 1.0);
    float shadow = 0.0;

    for (int x = -1; x <= 1; ++x)
        for (int y = -1; y <= 1; ++y)
            shadow += (c.z - bias > SampleSpot(slot, c.xy + vec2(x, y) * texel)) ? 1.0 : 0.0;

    return shadow / 9.0;
}

float SamplePoint(int slot, vec3 d)
{
#ifdef VERTEX_FEW_TEXTURES
    return 1.0;
#else
    if (slot == 0) return texture(uPointShadow0, d).r;
    return texture(uPointShadow1, d).r;
#endif
}

float PointShadow(int slot, vec3 lightPosition, float range, vec3 N)
{
    // Cada texel do cubo (512) cobre ~ distancia * 0,004 m: empurra a
    // amostra para fora da superficie nessa medida (evita listras).
    float distanceToLight = length(vWorldPosition - lightPosition);
    float texelWorld = distanceToLight * 0.004 + 0.005;
    vec3 L = normalize(lightPosition - vWorldPosition);
    float slope = 1.0 - max(dot(N, L), 0.0);
    vec3 d = vWorldPosition + N * texelWorld * (1.5 + 2.0 * slope) - lightPosition;
    float current = length(d) / range;
    float bias = texelWorld * 1.5 / range;
    float shadow = 0.0;

    // 4 amostras em volta (borda suave).
    vec3 side = normalize(abs(d.y) < 0.99 ? cross(d, vec3(0.0, 1.0, 0.0)) : cross(d, vec3(1.0, 0.0, 0.0)));
    vec3 up = normalize(cross(side, d));
    float spread = 0.012 * length(d);

    shadow += (current - bias > SamplePoint(slot, d + side * spread)) ? 1.0 : 0.0;
    shadow += (current - bias > SamplePoint(slot, d - side * spread)) ? 1.0 : 0.0;
    shadow += (current - bias > SamplePoint(slot, d + up * spread)) ? 1.0 : 0.0;
    shadow += (current - bias > SamplePoint(slot, d - up * spread)) ? 1.0 : 0.0;

    return shadow * 0.25;
}

// Luz de uma lampada/spot: some com a distancia (quadrado inverso) e
// chega a zero, suave, no alcance.
vec3 LocalLight(int i, vec3 N, vec3 V, vec3 albedo, float metallic, float roughness, vec3 F0)
{
    vec3 toLight = uLightPositions[i] - vWorldPosition;
    float distance = length(toLight);
    float range = max(uLightRanges[i], 0.01);

    if (distance >= range)
        return vec3(0.0);

    vec3 L = toLight / max(distance, 0.0001);
    float ratio = distance / range;
    float window = clamp(1.0 - ratio * ratio * ratio * ratio, 0.0, 1.0);
    float attenuation = window * window / (distance * distance + 1.0);

    // Spot: dentro do cone interno, cheia; ate o externo, vai sumindo.
    if (uLightCones[i].x > -1.5)
    {
        float cosAngle = dot(-L, normalize(uLightDirections[i]));
        attenuation *= smoothstep(uLightCones[i].y, uLightCones[i].x, cosAngle);
    }

    if (attenuation <= 0.0)
        return vec3(0.0);

    float NdotL = max(dot(N, L), 0.0);

    if (NdotL <= 0.0)
        return vec3(0.0);

    int slot = uLightShadows[i];

    if (slot >= 4)
        attenuation *= 1.0 - PointShadow(slot - 4, uLightPositions[i], range, N);
    else if (slot >= 0)
        attenuation *= 1.0 - SpotShadow(slot, N, L);

    vec3 H = normalize(V + L);
    float NdotV = max(dot(N, V), 0.0001);

    vec3 F = FresnelSchlick(max(dot(H, V), 0.0), F0);
    float D = DistributionGGX(N, H, roughness);
    float G = GeometrySmith(NdotV, NdotL, roughness);

    vec3 specular = (D * G * F) / max(4.0 * NdotV * NdotL, 0.001);
    vec3 kD = (vec3(1.0) - F) * (1.0 - metallic);

    return (kD * albedo / PI + specular) * uLightColors[i] * attenuation * NdotL;
}

// ============================================================
// SOMBRA DO SOL com PCF 3x3 (bordas suaves em vez de "serrilhado")
// ============================================================

float SampleCascade(int index, vec2 uv)
{
    if (index == 0) return texture(uShadowMap, uv).r;
#ifdef VERTEX_FEW_TEXTURES
    return index == 1 ? texture(uCascade1, uv).r : 1.0;
#else
    if (index == 1) return texture(uCascade1, uv).r;
    return texture(uCascade2, uv).r;
#endif
}

float CascadeShadow(vec3 N, vec3 L)
{
    float distance = length(uCameraPosition - vWorldPosition);
    int index = distance < uCascadeSplits.x ? 0 : (distance < uCascadeSplits.y ? 1 : 2);

    if (distance > uCascadeSplits.z)
        return 0.0;

    float texel = index == 0 ? uCascadeTexel.x : (index == 1 ? uCascadeTexel.y : uCascadeTexel.z);
    float slope = 1.0 - max(dot(N, L), 0.0);
    vec3 position = vWorldPosition + N * texel * (1.5 + 2.0 * slope);

    vec4 p = uCascadeMatrices[index] * vec4(position, 1.0);
    vec3 c = p.xyz / p.w * 0.5 + 0.5;

    if (c.z > 1.0 || c.x < 0.0 || c.x > 1.0 || c.y < 0.0 || c.y > 1.0)
        return 0.0;

    float step = 1.0 / max(uShadowMapSize, 1.0);
    float shadow = 0.0;

    for (int x = -1; x <= 1; ++x)
        for (int y = -1; y <= 1; ++y)
            shadow += (c.z - 0.0005 > SampleCascade(index, c.xy + vec2(x, y) * step)) ? 1.0 : 0.0;

    shadow /= 9.0;

    // Some aos poucos no fim da distancia (sem "corte" visivel).
    float fade = clamp((uCascadeSplits.z - distance) / (uCascadeSplits.z * 0.1), 0.0, 1.0);
    return shadow * fade;
}

float CalculateShadow(vec3 N, vec3 L)
{
    if (uUseShadowMap == 0)
        return 0.0;

    if (uCascadeCount > 0)
        return CascadeShadow(N, L);

    vec3 coords = vLightSpacePosition.xyz / vLightSpacePosition.w;
    coords = coords * 0.5 + 0.5;

    // Fora da area coberta pela luz: sem sombra.
    if (coords.z > 1.0 ||
        coords.x < 0.0 || coords.x > 1.0 ||
        coords.y < 0.0 || coords.y > 1.0)
    {
        return 0.0;
    }

    // Bias maior em superficies inclinadas em relacao a luz
    // (evita "shadow acne": listras na propria superficie).
    float NdotL = max(dot(N, L), 0.0);
    float bias = max(0.0025 * (1.0 - NdotL), 0.0005);

    float texel = 1.0 / max(uShadowMapSize, 1.0);
    float shadow = 0.0;

    for (int x = -1; x <= 1; ++x)
    {
        for (int y = -1; y <= 1; ++y)
        {
            float closest = texture(uShadowMap, coords.xy + vec2(x, y) * texel).r;
            shadow += (coords.z - bias > closest) ? 1.0 : 0.0;
        }
    }

    return shadow / 9.0;
}

// Normal map sem precisar de "tangentes" nos vertices: o eixo da
// textura e calculado pela variacao das coordenadas na tela.
mat3 CotangentFrame(vec3 N, vec3 p, vec2 uv)
{
    vec3 dp1 = dFdx(p);
    vec3 dp2 = dFdy(p);
    vec2 duv1 = dFdx(uv);
    vec2 duv2 = dFdy(uv);

    vec3 dp2perp = cross(dp2, N);
    vec3 dp1perp = cross(N, dp1);
    vec3 T = dp2perp * duv1.x + dp1perp * duv2.x;
    vec3 B = dp2perp * duv1.y + dp1perp * duv2.y;

    float invmax = inversesqrt(max(max(dot(T, T), dot(B, B)), 1e-20));
    return mat3(T * invmax, B * invmax, N);
}

// ============================================================
// RUIDO (agua e terreno)
// ============================================================
float Hash(vec2 p)
{
    p = fract(p * vec2(123.34, 456.21));
    p += dot(p, p + 45.32);
    return fract(p.x * p.y);
}

float ValueNoise(vec2 p)
{
    vec2 i = floor(p);
    vec2 f = fract(p);
    vec2 u = f * f * (3.0 - 2.0 * f);
    return mix(mix(Hash(i), Hash(i + vec2(1.0, 0.0)), u.x),
               mix(Hash(i + vec2(0.0, 1.0)), Hash(i + vec2(1.0, 1.0)), u.x), u.y);
}

// ============================================================
// TERRENO PINTADO: ate 8 camadas, mistura pela altura, relevo por
// camada e quebra da repeticao (uma 2a leitura girada misturada por ruido).
// ============================================================
vec3 TerrainAlbedo(out vec3 tangentNormal, out bool hasNormal)
{
    hasNormal = false;
    vec2 splatUV = vec2(vTexCoord.x, 1.0 - vTexCoord.y);
    splatUV = (splatUV * (uTerrainSplatRes - 1.0) + 0.5) / uTerrainSplatRes;
    vec4 wa = texture(uTerrainSplat0, splatUV);
    vec4 wb = texture(uTerrainSplat1, splatUV);
    float w[8] = float[8](wa.x, wa.y, wa.z, wa.w, wb.x, wb.y, wb.z, wb.w);

    // Derivadas fora dos "if" (dentro deles o mipmap fica errado).
    vec2 dx = dFdx(vTexCoord);
    vec2 dy = dFdy(vTexCoord);
    const float angle = 0.93;
    mat2 rot = mat2(cos(angle), sin(angle), -sin(angle), cos(angle));
    float variation = 0.0;

    if (uTerrainAntiTiling == 1)
    {
        variation = smoothstep(0.3, 0.7, ValueNoise(vWorldPosition.xz * 0.045)) * 0.65;
    }

    vec3 colors[8];
    vec3 normals[8];
    float heights[8];
    float total = 0.0;

    for (int i = 0; i < 8; ++i)
    {
        colors[i] = vec3(0.0);
        normals[i] = vec3(0.0, 0.0, 1.0);
        heights[i] = 0.0;

        if (i >= uTerrainLayerCount || w[i] < 0.002)
        {
            w[i] = 0.0;
            continue;
        }

        float repeat = uTerrainRepeat[i];
        vec2 uv1 = vTexCoord * repeat;
        vec2 uv2 = rot * (vTexCoord * repeat * 0.41) + vec2(0.37, 0.71);
        vec2 dx1 = dx * repeat, dy1 = dy * repeat;
        vec2 dx2 = rot * dx1 * 0.41, dy2 = rot * dy1 * 0.41;
        vec3 c = vec3(1.0);

        if (uTerrainHasTexture[i] == 1)
        {
            c = textureGrad(uTerrainAlbedo, vec3(uv1, float(i)), dx1, dy1).rgb;

            if (variation > 0.001)
                c = mix(c, textureGrad(uTerrainAlbedo, vec3(uv2, float(i)), dx2, dy2).rgb, variation);
        }

        // "Altura" da textura = o quanto ela e clara (pedras saltam, rejunte afunda).
        heights[i] = sqrt(dot(c, vec3(0.3, 0.59, 0.11)));
        colors[i] = c * uTerrainTint[i];

        if (uTerrainHasNormal[i] == 1)
        {
            vec3 n = textureGrad(uTerrainNormals, vec3(uv1, float(i)), dx1, dy1).xyz * 2.0 - 1.0;

            if (variation > 0.001)
            {
                vec3 n2 = textureGrad(uTerrainNormals, vec3(uv2, float(i)), dx2, dy2).xyz * 2.0 - 1.0;
                n2.xy = transpose(rot) * n2.xy;   // a 2a leitura esta girada: desgira o relevo
                n = mix(n, n2, variation);
            }

            n.xy *= uTerrainNormalStrength[i];
            normals[i] = n;
            hasNormal = true;
        }

        total += w[i];
    }

    total = max(total, 0.0001);

    // Mistura pela altura: onde duas camadas se encontram, a mais "alta"
    // (mais clara) ganha nas frestas em vez de virar um borrao.
    float best = 0.0;
    float score[8];

    for (int i = 0; i < 8; ++i)
    {
        score[i] = w[i] > 0.0 ? w[i] / total + heights[i] * uTerrainHeightBlend : -1.0;
        best = max(best, score[i]);
    }

    float depth = mix(1.0, 0.12, uTerrainHeightBlend);
    float sharpTotal = 0.0;
    float sharp[8];

    for (int i = 0; i < 8; ++i)
    {
        sharp[i] = max(score[i] - best + depth, 0.0);
        sharpTotal += sharp[i];
    }

    sharpTotal = max(sharpTotal, 0.0001);
    vec3 color = vec3(0.0);
    vec3 normal = vec3(0.0);

    for (int i = 0; i < 8; ++i)
    {
        float weight = mix(w[i] / total, sharp[i] / sharpTotal, uTerrainHeightBlend);
        color += colors[i] * weight;
        normal += normals[i] * weight;
    }

    // Variacao bem grande de claro/escuro: tira o "papel de parede" de longe.
    if (uTerrainAntiTiling == 1)
    {
        color *= mix(0.86, 1.1, ValueNoise(vWorldPosition.xz * 0.012));
    }

    tangentNormal = normal;
    return uBaseColor * vColor * color;
}

// ============================================================
// AGUA
// ============================================================
float LinearDepth(float depth)
{
    float n = uCameraClip.x;
    float f = uCameraClip.y;
    return n * f / max(f - depth * (f - n), 0.00001);
}

vec3 WaterNormal(vec2 p)
{
    float k = 6.2831853 / max(uWaveScale, 0.1);
    float t = uTime * uWaveSpeed;
    float a1 = p.x * k + t * 1.3;
    float a2 = (p.x * 0.6 + p.y * 0.8) * k * 1.37 + t * 1.7;
    float a3 = (p.x * -0.7 + p.y * 0.71) * k * 2.1 + t * 2.3;
    float dhdx = uWaveHeight * (0.5 * k * cos(a1) + 0.3 * 0.6 * 1.37 * k * cos(a2) + 0.2 * -0.7 * 2.1 * k * cos(a3));
    float dhdz = uWaveHeight * (0.3 * 0.8 * 1.37 * k * cos(a2) + 0.2 * 0.71 * 2.1 * k * cos(a3));

    // Marolas pequenas: duas camadas de ruido andando em sentidos opostos.
    vec2 q1 = p * 1.7 + vec2(t * 0.35, t * 0.2);
    vec2 q2 = p * 2.9 - vec2(t * 0.25, -t * 0.3);
    const float e = 0.08;
    float rx = (ValueNoise(q1 + vec2(e, 0.0)) - ValueNoise(q1 - vec2(e, 0.0))) +
               (ValueNoise(q2 + vec2(e, 0.0)) - ValueNoise(q2 - vec2(e, 0.0))) * 0.6;
    float rz = (ValueNoise(q1 + vec2(0.0, e)) - ValueNoise(q1 - vec2(0.0, e))) +
               (ValueNoise(q2 + vec2(0.0, e)) - ValueNoise(q2 - vec2(0.0, e))) * 0.6;

    return normalize(vec3(-dhdx - rx * 0.9, 1.0, -dhdz - rz * 0.9));
}

vec4 ShadeWater()
{
    vec3 N = WaterNormal(vWorldPosition.xz);
    vec3 V = normalize(uCameraPosition - vWorldPosition);

    // Visto de baixo (camera dentro da agua): vira a normal.
    if (dot(V, vec3(0.0, 1.0, 0.0)) < 0.0)
        N = -N;

    // Quanto de agua ha entre a superficie e o fundo (na direcao do olhar).
    float thickness = 4.0 * uWaterClarity;

    if (uWaterHasDepth == 1)
    {
        float scene = texture(uWaterDepth, gl_FragCoord.xy / uScreenSize).r;
        thickness = max(LinearDepth(scene) - LinearDepth(gl_FragCoord.z), 0.0);
    }

    float murk = 1.0 - exp(-thickness / max(uWaterClarity, 0.05));
    vec3 body = mix(uWaterShallow, uWaterDeep, murk);
    float alpha = mix(0.12, 0.94, murk);

    vec3 L = normalize(-uLightDirection);
    float shadow = 1.0 - CalculateShadow(vec3(0.0, 1.0, 0.0), L);
    vec3 sunLight = uLightColor * uLightIntensity;
    vec3 lit = body * (uAmbientColor * 0.9 + sunLight * max(L.y, 0.0) * 0.45 * mix(0.4, 1.0, shadow));

    // Reflexo do ceu (Fresnel: olhando de lado reflete mais).
    float NdotV = max(dot(N, V), 0.0);
    float fresnel = (0.02 + 0.98 * pow(1.0 - NdotV, 5.0)) * uWaterReflection;
    vec3 R = reflect(-V, N);
    R.y = abs(R.y);
    vec3 reflection = uSkyMode != 0
        ? SkyColor(R, 0.03)
        : mix(uAmbientColor * 0.6, uAmbientColor * 1.8, R.y * 0.5 + 0.5);

    // Brilho do sol nas ondas.
    vec3 H = normalize(L + V);
    float NdotH = max(dot(N, H), 0.0);
    vec3 glint = sunLight * (pow(NdotH, 600.0) * 8.0 + pow(NdotH, 80.0) * 0.25) * shadow * uWaterReflection;

    // Espuma na beira (onde a agua e rasa), quebrada por ruido que anda.
    float foam = 0.0;

    if (uWaterHasDepth == 1 && uWaterFoam > 0.0)
    {
        float edge = 1.0 - smoothstep(0.0, 0.25 + 0.6 * uWaterFoam, thickness);
        float pattern = ValueNoise(vWorldPosition.xz * 3.0 + vec2(uTime * 0.25, uTime * 0.1)) * 0.6 +
                        ValueNoise(vWorldPosition.xz * 7.0 - vec2(uTime * 0.2, 0.0)) * 0.4;
        foam = smoothstep(0.55, 0.75, pattern + edge * 0.55) * edge * uWaterFoam;
    }

    vec3 foamColor = (uAmbientColor + sunLight * max(L.y, 0.0) * mix(0.4, 1.0, shadow)) * 0.85;
    vec3 color = mix(lit, reflection * 0.85, fresnel);
    color = mix(color, foamColor, foam);
    alpha = clamp(max(alpha, fresnel) + foam, 0.0, 1.0);
    color += glint / max(alpha, 0.15);

    if (uFogEnabled == 1)
    {
        float distance = length(uCameraPosition - vWorldPosition);
        float fog = clamp((distance - uFogStart) / max(uFogEnd - uFogStart, 0.001), 0.0, 1.0);
        color = mix(color, uFogColor, fog);
        alpha = mix(alpha, 1.0, fog);
    }

    return vec4(color, alpha);
}

void main()
{
    if (uWater == 1)
    {
        FragColor = ShadeWater();
        return;
    }
    vec2 uv = vTexCoord * uUVScale;

    // --------------------------------------------------------
    // Cor base e transparencia. A textura e sRGB: o OpenGL ja
    // converte para linear na leitura (formato GL_SRGB8_ALPHA8).
    // --------------------------------------------------------
    vec4 textureColor = vec4(1.0);

    if (uUseTexture == 1)
    {
        textureColor = texture(uTexture, uv);
    }

    float alpha = textureColor.a * uOpacity;

    if (uAlphaMode == 1 && alpha < uAlphaCutoff)
        discard;

    vec3 albedo = uBaseColor * vColor * textureColor.rgb;

    vec3 terrainNormal = vec3(0.0, 0.0, 1.0);
    bool terrainHasNormal = false;

    if (uTerrainLayerCount > 0)
    {
        albedo = TerrainAlbedo(terrainNormal, terrainHasNormal);
        alpha = 1.0;
    }

    vec3 N = normalize(vNormal);

    if (uDoubleSided == 1 && !gl_FrontFacing)
        N = -N;

    if (uImpostor == 1)
    {
        // Normal guardada na foto: x = direita, y = cima, z = para a camera.
        vec3 n = texture(uImpostorNormal, vTexCoord).xyz * 2.0 - 1.0;
        vec3 forward = normalize(vNormal);
        vec3 right = normalize(cross(vec3(0.0, 1.0, 0.0), forward));
        N = normalize(right * n.x + vec3(0.0, 1.0, 0.0) * n.y + forward * n.z);
    }
    else if (terrainHasNormal)
    {
        N = normalize(CotangentFrame(N, vWorldPosition, vTexCoord) * normalize(terrainNormal));
    }
    else if (uUseNormalMap == 1)
    {
        vec3 tangentNormal = texture(uNormalMap, uv).xyz * 2.0 - 1.0;
        tangentNormal.xy *= uNormalStrength;
        N = normalize(CotangentFrame(N, vWorldPosition, uv) * tangentNormal);
    }

    vec3 V = normalize(uCameraPosition - vWorldPosition);
    vec3 L = normalize(-uLightDirection);
    vec3 H = normalize(V + L);

    float metallic = uMetallic;
    float roughness = uRoughness;

    if (uUseMetalRoughMap == 1)
    {
        vec4 mr = texture(uMetalRoughMap, uv);
        roughness *= mr.g;
        metallic *= mr.b;
    }

    metallic = clamp(metallic, 0.0, 1.0);
    roughness = clamp(roughness, 0.04, 1.0);

    float NdotL = max(dot(N, L), 0.0);
    float NdotV = max(dot(N, V), 0.0001);
    float HdotV = max(dot(H, V), 0.0);

    // --------------------------------------------------------
    // Luz direta do sol
    // --------------------------------------------------------
    vec3 F0 = mix(vec3(0.04), albedo, metallic);
    vec3 F = FresnelSchlick(HdotV, F0);
    float D = DistributionGGX(N, H, roughness);
    float G = GeometrySmith(NdotV, NdotL, roughness);

    vec3 specular = (D * G * F) / max(4.0 * NdotV * NdotL, 0.001);

    vec3 kD = (vec3(1.0) - F) * (1.0 - metallic);

    vec3 radiance = uLightColor * uLightIntensity;

    vec3 direct = (kD * albedo / PI + specular) * radiance * NdotL;

    direct *= 1.0 - CalculateShadow(N, L);

    // --------------------------------------------------------
    // Luz ambiente hemisferica: superficies viradas para cima
    // recebem a cor do "ceu", as viradas para baixo menos luz.
    // Reflexo: o ceu de verdade (gradiente ou foto) quando ligado;
    // senao uma aproximacao com a luz ambiente.
    // --------------------------------------------------------
    float skyFactor = N.y * 0.5 + 0.5;
    vec3 ambientLight = uUseSH == 1 ? EvaluateSH(N) : mix(uAmbientColor * 0.35, uAmbientColor, skyFactor);

    vec3 R = reflect(-V, N);
    vec3 reflectedLight;

    if (uUseProbeCube == 1)
    {
        reflectedLight = textureLod(uProbeCube, R, roughness * uProbeMaxLod).rgb;
    }
    else if (uSkyReflections == 1 && uSkyMode != 0)
    {
        reflectedLight = SkyColor(R, roughness);
    }
    else
    {
        float reflectionSky = R.y * 0.5 + 0.5;
        reflectedLight = mix(uAmbientColor * 0.35, uAmbientColor * 1.6, reflectionSky);
    }

    vec3 kSAmbient = FresnelSchlickRoughness(NdotV, F0, roughness);
    vec3 kDAmbient = (1.0 - kSAmbient) * (1.0 - metallic);

    vec3 ambient = kDAmbient * albedo * ambientLight +
                   kSAmbient * reflectedLight * (1.0 - roughness * 0.7);

    vec3 color = ambient + direct;

    for (int i = 0; i < uLightCount && i < MAX_LIGHTS; ++i)
    {
        color += LocalLight(i, N, V, albedo, metallic, roughness, F0);
    }

    // --------------------------------------------------------
    // Brilho proprio (nao depende de luz)
    // --------------------------------------------------------
    vec3 emission = uEmission;

    if (uUseEmissionMap == 1)
        emission *= texture(uEmissionMap, uv).rgb;

    color += emission;

    // --------------------------------------------------------
    // Nevoa
    // --------------------------------------------------------
    if (uFogEnabled == 1)
    {
        float distance = length(uCameraPosition - vWorldPosition);
        float fog = clamp((distance - uFogStart) / max(uFogEnd - uFogStart, 0.001), 0.0, 1.0);
        color = mix(color, uFogColor, fog);
    }

    FragColor = vec4(color, uAlphaMode == 2 ? alpha : 1.0);
}
