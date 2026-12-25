#version 450
layout(location=0) out vec3 pos;
layout(location=1) out vec3 normal;
layout(location=2) out vec2 tex;
layout(location=3) out vec2 uv;
layout(location=4) out vec3 shade;
void main() {
    vec2 p = vec2((gl_VertexIndex << 1) & 2, gl_VertexIndex & 2);
    gl_Position = vec4(p * 2.0 - 1.0,0.0,1.0);
    uv = p;
    tex = p * .9 + .05;
    pos = vec3(p * 89.0,3.0);
    normal = vec3(.1,.2,1.);
    shade = vec3(.84,.94,.92) + p.x*.05;
}
