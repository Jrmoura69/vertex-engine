#version 330 core

// Saida 0: cor (sem luz) e recorte. Saida 1: normal vista pela camera.
in vec3 vViewNormal;
in vec3 vColor;
in vec2 vTexCoord;

layout(location = 0) out vec4 OutColor;
layout(location = 1) out vec4 OutNormal;

uniform vec3      uBaseColor;
uniform sampler2D uTexture;
uniform int       uUseTexture;
uniform float     uAlphaCutoff;

void main()
{
    vec4 texel = uUseTexture == 1 ? texture(uTexture, vTexCoord) : vec4(1.0);
    if (texel.a < uAlphaCutoff) discard;

    vec3 n = normalize(vViewNormal);
    if (!gl_FrontFacing) n = -n;
    // Folhas finas: nunca de costas para a camera.
    if (n.z < 0.0) n.z = -n.z * 0.5;
    n = normalize(n);

    OutColor = vec4(uBaseColor * vColor * texel.rgb, 1.0);
    OutNormal = vec4(n * 0.5 + 0.5, 1.0);
}
