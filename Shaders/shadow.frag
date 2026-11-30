#version 330 core

in vec3 vWorldPosition;
in vec2 vTexCoord;

// Recorte (folhas, grades): o buraco da textura nao faz sombra.
uniform int       uAlphaCutout;
uniform float     uAlphaCutoff;
uniform float     uOpacity;
uniform sampler2D uTexture;
uniform int       uUseTexture;
uniform vec2      uUVScale;

// Lampada (mapa em cubo): guarda a distancia ate a luz (0 a 1 do alcance).
uniform int   uLinearDepth;
uniform vec3  uShadowLightPosition;
uniform float uShadowLightRange;

void main()
{
    if (uAlphaCutout == 1)
    {
        float alpha = uOpacity * (uUseTexture == 1 ? texture(uTexture, vTexCoord * uUVScale).a : 1.0);

        if (alpha < uAlphaCutoff)
            discard;
    }

    gl_FragDepth = uLinearDepth == 1
        ? clamp(length(vWorldPosition - uShadowLightPosition) / uShadowLightRange, 0.0, 1.0)
        : gl_FragCoord.z;
}
