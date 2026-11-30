#version 330 core

// Linhas do editor (grade, gizmos, caminhos): cor por vertice.
layout(location = 0) in vec3 aPosition;
layout(location = 1) in vec4 aColor;
uniform mat4 uViewProjection;
out vec4 vColor;
out vec3 vWorld;
void main() {
    vColor = aColor; vWorld = aPosition;
    gl_Position = uViewProjection * vec4(aPosition, 1.0);
}
