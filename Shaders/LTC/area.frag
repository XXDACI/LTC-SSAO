#version 330 core

in vec3 vWorldPos, vNormal;
uniform bool drawModel;
uniform bool drawEmitter;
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
        FragColor = vec4(col, 0.0);
        return;
    }

    vec3 P = vWorldPos;
    vec3 N = vec3(0.0, 1.0, 0.0);
    if (drawModel) {
        // Orient the entire visible face consistently. Flipping a smooth
        // normal per pixel produces bright seams at grazing angles.
        vec3 face = normalize(cross(dFdx(P), dFdy(P)));
        N = dot(vNormal, vNormal) > 1e-10 ? normalize(vNormal) : face;
        if (dot(face, N) < 0.0) N = -N;
        if (dot(cameraPos - P, N) <= 0.0) N = face;
    }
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
