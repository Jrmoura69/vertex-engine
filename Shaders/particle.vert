#version 330 core

// Particulas: quadrados virados para a camera (montados na CPU).
layout(location = 0) in vec3 aPosition;
layout(location = 1) in vec2 aTexCoord;
layout(location = 2) in vec4 aColor;

uniform mat4 uViewProjection;

out vec2 vTexCoord;
out vec4 vColor;
out vec3 vWorldPosition;

void main()
{
    vTexCoord = aTexCoord;
    vColor = aColor;
    vWorldPosition = aPosition;
    gl_Position = uViewProjection * vec4(aPosition, 1.0);
}
