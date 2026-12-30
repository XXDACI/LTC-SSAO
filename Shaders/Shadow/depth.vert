#version 330 core

layout(location = 0) in vec3 pos;

uniform mat4 lightMatrix;
uniform vec3 modelPosition;
uniform mat3 modelRotation;
uniform float modelScale;

void main()
{
    // Same placement as area.vert, seen from the light instead of the camera.
    vec3 world = modelRotation * (pos * modelScale) + modelPosition;
    gl_Position = lightMatrix * vec4(world, 1.0);
}
