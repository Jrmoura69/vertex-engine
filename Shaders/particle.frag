#version 330 core

in vec2 vTexCoord;
in vec4 vColor;
in vec3 vWorldPosition;
out vec4 FragColor;

uniform sampler2D uTexture;
uniform vec3  uCameraPosition;
uniform int   uFogEnabled;
uniform vec3  uFogColor;
uniform float uFogStart;
uniform float uFogEnd;
uniform int   uAdditive;

void main()
{
    vec4 c = texture(uTexture, vTexCoord) * vColor;

    if (c.a <= 0.002)
        discard;

    if (uFogEnabled == 1)
    {
        float fog = clamp((length(uCameraPosition - vWorldPosition) - uFogStart) / max(uFogEnd - uFogStart, 0.001), 0.0, 1.0);

        // Aditivas (fogo) somem na nevoa; as normais tomam a cor dela.
        if (uAdditive == 1)
            c.rgb *= 1.0 - fog;
        else
            c.rgb = mix(c.rgb, uFogColor, fog);
    }

    FragColor = c;
}
