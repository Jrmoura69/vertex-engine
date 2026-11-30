#version 330 core

// Foto da planta para o impostor (LOD): desenha a malha de um lado.
layout(location = 0) in vec3 aPosition;
layout(location = 1) in vec3 aNormal;
layout(location = 2) in vec3 aColor;
layout(location = 3) in vec2 aTexCoord;

uniform mat4 uView;
uniform mat4 uProjection;

out vec3 vViewNormal;
out vec3 vColor;
out vec2 vTexCoord;

void main()
{
    vViewNormal = mat3(uView) * aNormal;
    vColor = aColor;
    vTexCoord = aTexCoord;
    gl_Position = uProjection * uView * vec4(aPosition, 1.0);
}
