#version 330 core

layout(location = 0) in vec3 aPosition;
layout(location = 1) in vec3 aNormal;
layout(location = 2) in vec3 aColor;
layout(location = 3) in vec2 aTexCoord;
layout(location = 4) in vec4 aJoints;   // ossos que movem o vertice
layout(location = 5) in vec4 aWeights;  // quanto cada osso puxa
layout(location = 6) in mat4 aInstance; // folhagem: posicao de cada planta (6 a 9)

// Animacao com esqueleto (tem que bater com Vertex::MaxBones).
// Celular (OpenGL ES com 256 vetores de uniform no vertex shader): o
// backend define MAX_BONES 48 antes (Engine/RHI/OpenGL/GLDevice.cpp).
#ifndef MAX_BONES
#define MAX_BONES 100
#endif
uniform int uSkinned;
uniform mat4 uBones[MAX_BONES];

uniform mat4 uModel;
uniform mat4 uNormalMatrix; // inversa-transposta do modelo (calculada na CPU)
uniform mat4 uView;
uniform mat4 uProjection;
uniform mat4 uLightSpaceMatrix;
uniform vec3 uCameraPosition;
uniform float uTime;

// Folhagem desenhada em lote (instancias).
uniform int   uInstanced;
uniform float uFoliageHeight;   // altura da malha (o vento mexe mais em cima)
uniform float uWindStrength;    // metros que a ponta balanca
uniform vec2  uFoliageFade;     // comeca a sumir / sumiu (metros)
uniform vec3  uFoliageTint;

// LOD da folhagem: a partir de uImpostorRange.x a planta vira impostor.
uniform vec2  uImpostorRange;
uniform int   uImpostor;        // este desenho e o impostor (quadro virado para a camera)
uniform vec3  uImpostorSize;    // largura, altura e base (y minimo) da planta
uniform float uImpostorFrames;  // fotos em volta da planta (colunas da imagem)

// Agua: ondas (a mesma conta de Water::WaveOffset no C++).
uniform int   uWater;
uniform float uWaveHeight;
uniform float uWaveScale;
uniform float uWaveSpeed;

out vec3 vNormal;
out vec3 vColor;
out vec3 vWorldPosition;
out vec2 vTexCoord;
out vec4 vLightSpacePosition;

mat4 SkinMatrix()
{
    float total = aWeights.x + aWeights.y + aWeights.z + aWeights.w;

    if (uSkinned == 0 || total <= 0.0)
    {
        return mat4(1.0);
    }

    return uBones[int(aJoints.x)] * aWeights.x +
           uBones[int(aJoints.y)] * aWeights.y +
           uBones[int(aJoints.z)] * aWeights.z +
           uBones[int(aJoints.w)] * aWeights.w;
}

float WaveOffset(vec2 p)
{
    float k = 6.2831853 / max(uWaveScale, 0.1);
    float t = uTime * uWaveSpeed;
    float h = sin(p.x * k + t * 1.3) * 0.5;
    h += sin((p.x * 0.6 + p.y * 0.8) * k * 1.37 + t * 1.7) * 0.3;
    h += sin((p.x * -0.7 + p.y * 0.71) * k * 2.1 + t * 2.3) * 0.2;
    return h * uWaveHeight;
}

void main()
{
    if (uImpostor == 1)
    {
        mat4 instance = aInstance;
        float random = instance[0][3];
        instance[0][3] = 0.0;
        vec3 base = instance[3].xyz;
        float scale = length(instance[1].xyz);
        float distance = length(base - uCameraPosition) * (0.85 + 0.3 * random);
        float show = step(uImpostorRange.x, distance) * (1.0 - smoothstep(uFoliageFade.x, uFoliageFade.y, distance));

        vec3 toCamera = uCameraPosition - base;
        toCamera.y = 0.0;
        vec3 forward = length(toCamera) > 0.001 ? normalize(toCamera) : vec3(0.0, 0.0, 1.0);
        vec3 right = normalize(cross(vec3(0.0, 1.0, 0.0), forward));

        // Qual foto: o lado da planta que esta virado para a camera.
        float frames = max(uImpostorFrames, 1.0);
        float angle = atan(dot(forward, instance[0].xyz), dot(forward, instance[2].xyz));
        float frame = mod(floor(angle / (6.2831853 / frames) + 0.5), frames);

        vec3 world = base + (right * aPosition.x * uImpostorSize.x +
                             vec3(0.0, 1.0, 0.0) * (uImpostorSize.z + aPosition.y * uImpostorSize.y)) * scale * show;
        vWorldPosition = world;
        vNormal = forward;
        vColor = uFoliageTint * mix(0.8, 1.15, random);
        vTexCoord = vec2((frame + aPosition.x + 0.5) / frames, aPosition.y);
        vLightSpacePosition = uLightSpaceMatrix * vec4(world, 1.0);
        gl_Position = uProjection * uView * vec4(world, 1.0);
        return;
    }

    if (uInstanced == 1)
    {
        mat4 instance = aInstance;
        float random = instance[0][3];
        instance[0][3] = 0.0;

        // Longe da camera a planta encolhe ate sumir (cada uma num ponto).
        vec3 origin = instance[3].xyz;
        float distance = length(origin - uCameraPosition) * (0.85 + 0.3 * random);
        float fade = 1.0 - smoothstep(uFoliageFade.x, uFoliageFade.y, distance);
        if (uImpostorRange.x > 0.0) fade *= 1.0 - step(uImpostorRange.x, distance);

        vec4 world = instance * vec4(aPosition * fade, 1.0);

        if (uWindStrength > 0.0)
        {
            float h = clamp(aPosition.y / max(uFoliageHeight, 0.01), 0.0, 1.0);
            float bend = h * h;
            vec2 sway = vec2(sin(uTime * 1.6 + origin.x * 0.35 + random * 6.28),
                             cos(uTime * 1.1 + origin.z * 0.31 + random * 3.1));
            sway += 0.35 * vec2(sin(uTime * 4.3 + origin.x + aPosition.y * 3.0), cos(uTime * 3.7 + origin.z));
            world.xz += sway * uWindStrength * bend;
        }

        vWorldPosition = world.xyz;
        vNormal = mat3(instance) * aNormal;
        vColor = aColor * uFoliageTint * mix(0.8, 1.15, random);
        vTexCoord = aTexCoord;
        vLightSpacePosition = uLightSpaceMatrix * world;
        gl_Position = uProjection * uView * world;
        return;
    }

    mat4 skin = SkinMatrix();

    vec4 worldPosition = uModel * (skin * vec4(aPosition, 1.0));

    if (uWater == 1)
    {
        worldPosition.y += WaveOffset(worldPosition.xz);
    }

    vWorldPosition = worldPosition.xyz;

    // Antes: mat3(uModel) * aNormal — errado com escala nao uniforme.
    vNormal = mat3(uNormalMatrix) * (mat3(skin) * aNormal);

    vColor = aColor;
    vTexCoord = aTexCoord;

    vLightSpacePosition = uLightSpaceMatrix * worldPosition;

    gl_Position = uProjection * uView * worldPosition;
}
