#version 330 core

// Telas do jogo (HUD, menus): posicao em pixels, (0,0) no canto de cima.
layout(location = 0) in vec2 aPosition;
layout(location = 1) in vec2 aTexCoord;
layout(location = 2) in vec4 aColor;
uniform vec2 uScreenSize;
out vec2 vTexCoord;
out vec4 vColor;
void main()
{
    vTexCoord = aTexCoord;
    vColor = aColor;
    vec2 ndc = aPosition / uScreenSize * 2.0 - 1.0;
    gl_Position = vec4(ndc.x, -ndc.y, 0.0, 1.0);
}
