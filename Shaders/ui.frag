#version 330 core
#ifdef VULKAN
#extension GL_ARB_shading_language_420pack : require
#endif

in vec2 vTexCoord;
in vec4 vColor;
// No Vulkan a textura fica fixa no binding 1 (o 0 e o bloco de uniforms):
// o glslang mais novo (Vulkan SDK 1.4.363) chegava a dar 0 para ela.
#ifdef VULKAN
layout(binding = 1) uniform sampler2D uTexture;
#else
uniform sampler2D uTexture;
#endif
out vec4 FragColor;
void main()
{
    FragColor = vColor * texture(uTexture, vTexCoord);
}
