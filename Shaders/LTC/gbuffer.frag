#version 330 core

// First pass of deferred rendering. Stores the surface, computes no light.
in vec3 vWorldPos, vNormal;
uniform bool drawModel;
uniform vec3 cameraPos;
layout(location = 0) out vec4 gBase;
layout(location = 1) out vec2 gNormal;
layout(location = 2) out vec4 gMaterial;

#include "surface.glsl"
#include "material.glsl"
#include "gbuffer.glsl"

void main()
{
    vec3 V = normalize(cameraPos - vWorldPos);
    Surface s = drawModel ? ModelSurface(ModelNormal(vWorldPos, vNormal, cameraPos))
                          : FloorSurface(vWorldPos, V);
    Pack(s, gBase, gNormal, gMaterial);
}
