#version 330 core

// Some aos poucos longe da camera (uFadeDistance > 0).
in vec4 vColor;
in vec3 vWorld;
uniform vec3 uCameraPosition;
uniform float uFadeDistance;
out vec4 FragColor;
void main() {
    float alpha = vColor.a;
    if (uFadeDistance > 0.0) {
        float d = distance(vWorld, uCameraPosition);
        alpha *= 1.0 - smoothstep(uFadeDistance * 0.5, uFadeDistance, d);
    }
    if (alpha <= 0.001) discard;
    FragColor = vec4(vColor.rgb, alpha);
}
