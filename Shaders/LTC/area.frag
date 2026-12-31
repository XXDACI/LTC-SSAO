#version 330 core

in vec3 vWorldPos, vNormal;
uniform bool drawModel;
uniform bool drawEmitter;
uniform float emitterTag; // 0, -1, -2... says which light a clicked pixel belongs to.
uniform vec3 cameraPos;
out vec4 FragColor;

#include "surface.glsl"
#include "material.glsl"
#include "light.glsl"

void main()
{
    if (drawEmitter)
    {
        vec3 col = (twoSided || gl_FrontFacing) ? ToLinear(lightColor) * lightIntensity : vec3(0.0);
        // The HDR alpha channel masks uniform emitters out of floor dithering.
        FragColor = vec4(col, emitterTag);
        return;
    }

    vec3 P = vWorldPos;
    vec3 N = drawModel ? ModelNormal(P, vNormal, cameraPos) : vec3(0.0, 1.0, 0.0);
    // HDR alpha is a surface tag, never opacity. Both receiving surfaces
    // stay above the display shader's 0.5 dithering threshold.
    float surfaceTag = drawModel ? 2.0 : 1.0;
    if (dot(cameraPos - P, N) <= 0.0)
    {
        FragColor = vec4(0, 0, 0, surfaceTag);
        return;
    }
    vec3 V = normalize(cameraPos - P);
    Surface s = drawModel ? ModelSurface(N) : FloorSurface(P, V);
    FragColor = vec4(Shade(s, P, V), surfaceTag);
}
