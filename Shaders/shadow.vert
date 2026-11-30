#version 330 core

// Profundidade vista pela luz (sol, spots e lampadas).

layout(location = 0) in vec3 aPosition;
layout(location = 3) in vec2 aTexCoord;
layout(location = 4) in vec4 aJoints;
layout(location = 5) in vec4 aWeights;
layout(location = 6) in mat4 aInstance;   // folhagem (6 a 9)

// Celular (OpenGL ES com 256 vetores de uniform no vertex shader): o
// backend define MAX_BONES 48 antes (Engine/RHI/OpenGL/GLDevice.cpp).
#ifndef MAX_BONES
#define MAX_BONES 100
#endif
uniform int uSkinned;
uniform mat4 uBones[MAX_BONES];

uniform mat4 uModel;
uniform mat4 uLightSpaceMatrix;

uniform int  uInstanced;
uniform vec2 uFoliageFade;
uniform vec3 uCameraPosition;
uniform vec2  uImpostorRange;
uniform int   uImpostor;
uniform vec3  uImpostorSize;
uniform float uImpostorFrames;

out vec3 vWorldPosition;
out vec2 vTexCoord;

void main()
{
    if (uImpostor == 1)
    {
        // Mesmo quadro que a camera ve (a sombra fica com o formato da planta).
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
        float frames = max(uImpostorFrames, 1.0);
        float angle = atan(dot(forward, instance[0].xyz), dot(forward, instance[2].xyz));
        float frame = mod(floor(angle / (6.2831853 / frames) + 0.5), frames);
        vec3 world = base + (right * aPosition.x * uImpostorSize.x +
                             vec3(0.0, 1.0, 0.0) * (uImpostorSize.z + aPosition.y * uImpostorSize.y)) * scale * show;
        vWorldPosition = world;
        vTexCoord = vec2((frame + aPosition.x + 0.5) / frames, aPosition.y);
        gl_Position = uLightSpaceMatrix * vec4(world, 1.0);
        return;
    }

    if (uInstanced == 1)
    {
        mat4 instance = aInstance;
        float random = instance[0][3];
        instance[0][3] = 0.0;
        float distance = length(instance[3].xyz - uCameraPosition) * (0.85 + 0.3 * random);
        float fade = 1.0 - smoothstep(uFoliageFade.x, uFoliageFade.y, distance);
        if (uImpostorRange.x > 0.0) fade *= 1.0 - step(uImpostorRange.x, distance);
        vec4 world = instance * vec4(aPosition * fade, 1.0);
        vWorldPosition = world.xyz;
        vTexCoord = aTexCoord;
        gl_Position = uLightSpaceMatrix * world;
        return;
    }

    mat4 skin = mat4(1.0);
    float total = aWeights.x + aWeights.y + aWeights.z + aWeights.w;

    // Personagem animado: a sombra acompanha a pose.
    if (uSkinned != 0 && total > 0.0)
    {
        skin = uBones[int(aJoints.x)] * aWeights.x +
               uBones[int(aJoints.y)] * aWeights.y +
               uBones[int(aJoints.z)] * aWeights.z +
               uBones[int(aJoints.w)] * aWeights.w;
    }

    vec4 world = uModel * skin * vec4(aPosition, 1.0);

    vWorldPosition = world.xyz;
    vTexCoord = aTexCoord;

    gl_Position = uLightSpaceMatrix * world;
}
