#version 330 core

layout(location = 0) in vec3 pos;

uniform mat4 mvp;
uniform bool drawModel;
uniform vec3 modelPosition;
uniform mat3 modelRotation;
uniform float modelScale;

layout(location = 1) in vec3 normal;
out vec3 vWorldPos;
out vec3 vNormal;

void main()
{
    vWorldPos = drawModel ? modelRotation * (pos * modelScale) + modelPosition : pos;
    // Positive uniform scale leaves the normal direction unchanged.
    vNormal = drawModel ? modelRotation * normal : normal;
    gl_Position = mvp * vec4(vWorldPos, 1.0);
}
