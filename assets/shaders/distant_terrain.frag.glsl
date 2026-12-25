#version 450

layout(set = 0, binding = 0) uniform PerFrame {
    mat4 view;
    mat4 projection;
    mat4 lightSpaceMatrix;
    vec4 lightDir;
    vec4 lightColor;
    vec4 ambientColor;
    vec4 viewPos;
    vec4 fogColor;
    vec4 fogParams;
    vec4 shadowParams;
};

layout(location = 0) in vec3 FragPos;
layout(location = 1) in vec3 Normal;

layout(location = 0) out vec4 outColor;

void main() {
    // A neutral earth tone under the zone's own light. At these distances the
    // fog carries almost all of the colour; this only keeps the silhouette.
    const vec3 albedo = vec3(0.30, 0.28, 0.22);
    vec3 n = normalize(Normal);
    float diff = max(dot(n, normalize(-lightDir.xyz)), 0.0);
    vec3 color = albedo * (ambientColor.rgb + diff * lightColor.rgb);
    float dist = length(viewPos.xyz - FragPos);
    float fogFactor = clamp((fogParams.y - dist) / max(fogParams.y - fogParams.x, 1e-3), 0.0, 1.0);
    outColor = vec4(mix(fogColor.rgb, color, fogFactor), 1.0);
}
