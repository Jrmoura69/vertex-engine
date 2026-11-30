#version 330 core

// Ceu: gradiente calculado, foto panoramica 360 (equiretangular) ou ceu
// fisico (atmosfera com espalhamento de Rayleigh e Mie, nuvens e estrelas).
//
// uPass 0: ceu na tela (atras de tudo).
// uPass 1: atmosfera do ceu fisico numa imagem 360 pequena (o passe 0 le
//          dela; e caro demais calcular por pixel da tela).
// uPass 2: imagem 360 do ceu sem o disco do sol, usada como luz ambiente
//          e reflexo (iluminacao indireta).
in vec2 vUV;
out vec4 FragColor;

uniform mat4      uInverseViewProjection;
uniform int       uPass;
uniform int       uSkyMode;       // 1 gradiente, 2 foto, 3 fisico
uniform vec3      uSkyTop;        // linear
uniform vec3      uSkyHorizon;
uniform vec3      uSkyGround;
uniform sampler2D uSkyTexture;    // foto (modo 2) ou atmosfera pronta (modo 3)
uniform float     uSkyIntensity;
uniform float     uSkyRotation;

uniform int   uSunDisk;
uniform vec3  uSunDirection;      // para onde os raios viajam
uniform vec3  uSunColor;          // cor * intensidade

// Ceu fisico
uniform vec3  uSunToward;         // direcao para o sol de verdade (mesmo de noite)
uniform float uTurbidity;
uniform float uClouds;            // cobertura 0 a 1
uniform float uCloudTime;         // tempo * velocidade do vento
uniform int   uStars;

uniform int   uFogEnabled;
uniform int   uFogAffectsSky;
uniform vec3  uFogColor;

const float PI = 3.14159265359;

vec3 GradientSky(vec3 d)
{
    float y = d.y;
    vec3 up = mix(uSkyHorizon, uSkyTop, pow(clamp(y, 0.0, 1.0), 0.55));
    vec3 down = mix(uSkyHorizon, uSkyGround, pow(clamp(-y, 0.0, 1.0), 0.35));
    return mix(down, up, smoothstep(-0.02, 0.02, y));
}

vec2 EquirectUV(vec3 d, float rotation)
{
    float u = atan(d.z, d.x) / (2.0 * PI) + 0.5 + rotation / (2.0 * PI);
    float v = 1.0 - acos(clamp(d.y, -1.0, 1.0)) / PI;
    return vec2(u, v);
}

vec3 EquirectDirection(vec2 uv)
{
    float phi = (uv.x - 0.5) * 2.0 * PI;
    float theta = (1.0 - uv.y) * PI;
    return vec3(sin(theta) * cos(phi), cos(theta), sin(theta) * sin(phi));
}

// ------------------------------------------------------------------
// Atmosfera (espalhamento simples, como em "Scratchapixel")
// ------------------------------------------------------------------
const float EarthRadius = 6360e3;
const float AtmosphereRadius = 6420e3;
const vec3  BetaRayleigh = vec3(5.8e-6, 13.5e-6, 33.1e-6);
const float HeightRayleigh = 7994.0;
const float HeightMie = 1200.0;

float RaySphereFar(vec3 origin, vec3 dir, float radius)
{
    float b = dot(origin, dir);
    float c = dot(origin, origin) - radius * radius;
    float h = b * b - c;
    if (h < 0.0) return -1.0;
    return -b + sqrt(h);
}

vec3 Atmosphere(vec3 dir, vec3 toSun)
{
    vec3 origin = vec3(0.0, EarthRadius + 2.0, 0.0);
    // Abaixo do horizonte: usa o horizonte (o chao cobre o resto).
    dir.y = max(dir.y, 0.0);
    dir = normalize(dir);

    float betaMie = 21e-6 * clamp(uTurbidity, 1.0, 10.0) / 2.5;
    float far = RaySphereFar(origin, dir, AtmosphereRadius);
    const int Steps = 12;
    const int LightSteps = 4;
    float stepLength = far / float(Steps);
    float mu = dot(dir, toSun);
    float phaseR = 3.0 / (16.0 * PI) * (1.0 + mu * mu);
    const float g = 0.76;
    float phaseM = 3.0 / (8.0 * PI) * ((1.0 - g * g) * (1.0 + mu * mu)) /
                   ((2.0 + g * g) * pow(max(1.0 + g * g - 2.0 * g * mu, 1e-4), 1.5));

    vec3 sumR = vec3(0.0);
    vec3 sumM = vec3(0.0);
    float depthR = 0.0;
    float depthM = 0.0;

    for (int i = 0; i < Steps; ++i)
    {
        vec3 p = origin + dir * (stepLength * (float(i) + 0.5));
        float height = length(p) - EarthRadius;
        float hr = exp(-height / HeightRayleigh) * stepLength;
        float hm = exp(-height / HeightMie) * stepLength;
        depthR += hr;
        depthM += hm;

        // Luz do sol ate este ponto (quanto ar ela atravessou).
        float lightFar = RaySphereFar(p, toSun, AtmosphereRadius);
        float lightStep = lightFar / float(LightSteps);
        float lightR = 0.0;
        float lightM = 0.0;
        bool blocked = false;

        for (int j = 0; j < LightSteps; ++j)
        {
            vec3 q = p + toSun * (lightStep * (float(j) + 0.5));
            float qh = length(q) - EarthRadius;
            if (qh < 0.0) { blocked = true; break; }
            lightR += exp(-qh / HeightRayleigh) * lightStep;
            lightM += exp(-qh / HeightMie) * lightStep;
        }

        if (!blocked)
        {
            vec3 tau = BetaRayleigh * (depthR + lightR) + betaMie * 1.1 * (depthM + lightM);
            vec3 attenuation = exp(-tau);
            sumR += attenuation * hr;
            sumM += attenuation * hm;
        }
    }

    return (sumR * BetaRayleigh * phaseR + sumM * betaMie * phaseM) * 20.0;
}

// Ruido para nuvens e estrelas.
float Hash(vec2 p)
{
    p = fract(p * vec2(123.34, 456.21));
    p += dot(p, p + 45.32);
    return fract(p.x * p.y);
}

float Noise(vec2 p)
{
    vec2 i = floor(p);
    vec2 f = fract(p);
    vec2 u = f * f * (3.0 - 2.0 * f);
    return mix(mix(Hash(i), Hash(i + vec2(1.0, 0.0)), u.x), mix(Hash(i + vec2(0.0, 1.0)), Hash(i + vec2(1.0, 1.0)), u.x), u.y);
}

float Fbm(vec2 p, int octaves)
{
    float value = 0.0;
    float amplitude = 0.5;
    for (int i = 0; i < octaves; ++i)
    {
        value += amplitude * Noise(p);
        p = p * 2.03 + vec2(17.1, 9.3);
        amplitude *= 0.5;
    }
    return value;
}

// Nuvens num "teto" a 2 km: cor (ja com luz) e cobertura.
vec4 Clouds(vec3 d, vec3 toSun, vec3 sunLight, vec3 skyLight, int octaves)
{
    if (uClouds <= 0.001 || d.y <= 0.01) return vec4(0.0);

    vec2 p = d.xz / (d.y + 0.08) * 1.6 + vec2(uCloudTime * 0.012, uCloudTime * 0.004);
    float n = Fbm(p, octaves);
    float coverage = clamp(uClouds, 0.0, 1.0);
    float density = smoothstep(1.0 - coverage * 0.85 - 0.12, 1.0 - coverage * 0.85 + 0.22, n);
    // Mais espessa = parte de baixo mais escura; borda clara contra o sol.
    float thickness = smoothstep(0.35, 1.0, n);
    float towardSun = pow(max(dot(d, toSun), 0.0), 6.0);
    vec3 lit = sunLight * (0.55 - 0.35 * thickness + towardSun * 0.6) + skyLight * (0.9 - 0.3 * thickness);
    float fadeHorizon = smoothstep(0.01, 0.18, d.y);
    return vec4(lit, density * fadeHorizon);
}

vec3 Stars(vec3 d)
{
    if (d.y <= 0.0) return vec3(0.0);
    vec2 p = EquirectUV(d, 0.0) * vec2(1400.0, 700.0);
    vec2 cell = floor(p);
    float h = Hash(cell);
    if (h < 0.985) return vec3(0.0);
    vec2 center = cell + vec2(Hash(cell + 3.1), Hash(cell + 7.7));
    float spot = smoothstep(0.7, 0.0, length(p - center));
    return vec3(0.9, 0.95, 1.0) * spot * (h - 0.985) * 120.0 * smoothstep(0.0, 0.2, d.y);
}

vec3 PhysicalSky(vec3 d, bool withDisk, int cloudOctaves)
{
    vec3 toSun = normalize(uSunToward);
    vec3 color = textureLod(uSkyTexture, EquirectUV(d, 0.0), 0.0).rgb;
    float night = 1.0 - smoothstep(-0.22, -0.02, toSun.y);

    // Crepusculo: o ceu continua claro um tempo depois do por do sol (luz
    // espalhada mais de uma vez, que a conta simples nao pega).
    float twilight = smoothstep(-0.25, -0.01, toSun.y) * (1.0 - smoothstep(0.0, 0.18, toSun.y));
    vec2 sunFlat = normalize(toSun.xz + vec2(1e-4));
    float towardSunset = 0.5 + 0.5 * dot(normalize(d.xz + vec2(1e-4)), sunFlat);
    color += mix(vec3(0.05, 0.06, 0.12), vec3(0.32, 0.16, 0.08), towardSunset * (1.0 - clamp(d.y, 0.0, 1.0))) * twilight * 0.6;

    // Noite: luz azulada da lua e das estrelas, e as estrelas.
    color += vec3(0.010, 0.016, 0.035) * night;
    if (uStars == 1) color += Stars(d) * night * (1.0 - clamp(uClouds, 0.0, 1.0));

    vec3 sunLight = uSunColor;
    vec3 skyLight = textureLod(uSkyTexture, vec2(0.5, 0.85), 0.0).rgb + vec3(0.03, 0.04, 0.07) * night +
                    vec3(0.35, 0.2, 0.12) * twilight;
    vec4 cloud = Clouds(d, toSun, sunLight, skyLight, cloudOctaves);

    if (withDisk && uSunDisk == 1)
    {
        // Sol (de dia) ou lua (de noite: oposta ao sol).
        float c = dot(d, toSun);
        float disk = smoothstep(0.99985, 0.99993, c) * step(-0.02, toSun.y);
        color += uSunColor * disk * 40.0 * (1.0 - cloud.a);
        vec3 toMoon = normalize(vec3(-toSun.x, max(-toSun.y, 0.2), -toSun.z));
        float moon = smoothstep(0.99975, 0.99985, dot(d, toMoon)) * night;
        color += vec3(0.8, 0.85, 0.95) * moon * 1.5 * (1.0 - cloud.a);
    }

    color = mix(color, cloud.rgb, cloud.a);

    // Abaixo do horizonte: chao escuro na cor do ceu.
    if (d.y < 0.0)
    {
        vec3 ground = uSkyGround * (skyLight * 0.6 + sunLight * max(toSun.y, 0.0) * 0.12);
        color = mix(color, ground, smoothstep(0.0, -0.08, d.y));
    }

    return color;
}

void main()
{
    vec3 d;

    if (uPass == 0)
    {
        vec4 farPoint = uInverseViewProjection * vec4(vUV * 2.0 - 1.0, 1.0, 1.0);
        vec4 nearPoint = uInverseViewProjection * vec4(vUV * 2.0 - 1.0, -1.0, 1.0);
        d = normalize(farPoint.xyz / farPoint.w - nearPoint.xyz / nearPoint.w);
    }
    else
    {
        d = EquirectDirection(vUV);
    }

    if (uPass == 1)
    {
        FragColor = vec4(Atmosphere(d, normalize(uSunToward)), 1.0);
        return;
    }

    vec3 color;

    if (uSkyMode == 3)
    {
        color = PhysicalSky(d, uPass == 0, uPass == 0 ? 5 : 3);
    }
    else if (uSkyMode == 2)
    {
        color = textureLod(uSkyTexture, EquirectUV(d, uSkyRotation), 0.0).rgb;
    }
    else
    {
        color = GradientSky(d);

        if (uSunDisk == 1 && uPass == 0)
        {
            vec3 toSun = normalize(-uSunDirection);
            float c = dot(d, toSun);
            float disk = smoothstep(0.9993, 0.9997, c);
            float glow = pow(max(c, 0.0), 64.0) * 0.25 + pow(max(c, 0.0), 8.0) * 0.06;
            color += uSunColor * (disk * 12.0 + glow) * step(-0.05, toSun.y);
        }
    }

    color *= uSkyIntensity;

    // Nevoa engole o horizonte (so na tela: a luz ambiente usa o ceu limpo).
    if (uPass == 0 && uFogEnabled == 1 && uFogAffectsSky == 1)
    {
        // Ceu fisico ja tem a bruma do horizonte: a nevoa so cobre a beirada.
        float fog = uSkyMode == 3 ? 1.0 - smoothstep(-0.02, 0.1, d.y) : 1.0 - smoothstep(0.0, 0.35, d.y);
        color = mix(color, uFogColor, fog);
    }

    FragColor = vec4(max(color, vec3(0.0)), 1.0);
}
