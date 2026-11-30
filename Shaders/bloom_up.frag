#version 330 core

// Bloom, subida: amplia e soma (filtro "tenda" 3x3).
in vec2 vUV;
out vec4 FragColor;

uniform sampler2D uSource;
uniform vec2      uTexel;

void main()
{
    vec2 t = uTexel;
    vec3 c = texture(uSource, vUV).rgb * 4.0;
    c += (texture(uSource, vUV + vec2(-t.x, 0.0)).rgb + texture(uSource, vUV + vec2(t.x, 0.0)).rgb +
          texture(uSource, vUV + vec2(0.0, -t.y)).rgb + texture(uSource, vUV + vec2(0.0, t.y)).rgb) * 2.0;
    c += texture(uSource, vUV + vec2(-t.x, -t.y)).rgb + texture(uSource, vUV + vec2(t.x, -t.y)).rgb +
         texture(uSource, vUV + vec2(-t.x, t.y)).rgb + texture(uSource, vUV + vec2(t.x, t.y)).rgb;

    FragColor = vec4(c / 16.0, 1.0);
}
