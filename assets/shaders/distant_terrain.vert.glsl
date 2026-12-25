#version 450

// The WDL far terrain (rendering/distant_terrain_mesh.hpp): untextured ground
// beyond the loaded ADTs, lit by the zone light and drowned in its fog.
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

layout(location = 0) in vec3 aPosition;
layout(location = 1) in vec3 aNormal;

layout(location = 0) out vec3 FragPos;
layout(location = 1) out vec3 Normal;

void main() {
    FragPos = aPosition;
    Normal = aNormal;
    gl_Position = projection * view * vec4(aPosition, 1.0);
}
