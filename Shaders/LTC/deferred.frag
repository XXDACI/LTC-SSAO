#version 330 core

// Second pass of deferred rendering. Lights each visible pixel once.
uniform sampler2D gBase, gNormal, gMaterial, gDepth;
uniform sampler2D occlusion; // From SSAO, 1 = open.
uniform bool useOcclusion; // Off when SSAO was not drawn.
uniform vec3 cameraPos;
uniform mat4 view;
out vec4 FragColor;

#include "surface.glsl"
#include "gbuffer.glsl"
#include "light.glsl"

void main()
{
    ivec2 pixel = ivec2(gl_FragCoord.xy);
    vec4 material = texelFetch(gMaterial, pixel, 0);
    int id = SurfaceId(material);
    if (id == 0) { FragColor = vec4(0, 0, 0, 1); return; } // Tagged like the floor.

    Surface s = Unpack(texelFetch(gBase, pixel, 0), texelFetch(gNormal, pixel, 0).rg, material);
    if (useOcclusion) s.ao *= texelFetch(occlusion, pixel, 0).r; // Dims the ambient light only.
    vec3 fromCamera = ViewPosition(gl_FragCoord.xy, vec2(textureSize(gDepth, 0)),
                                   texelFetch(gDepth, pixel, 0).r);
    vec3 P = cameraPos + transpose(mat3(view)) * fromCamera;
    if (!s.model) P.y = 0.0; // The floor is exactly there. Drops the rounding of the depth.
    // Seen from behind. The stored floor normal may lean, so ask its plane instead.
    vec3 face = s.model ? s.normal : vec3(0.0, 1.0, 0.0);
    vec3 col = dot(cameraPos - P, face) > 0.0 ? Shade(s, P, normalize(cameraPos - P)) : vec3(0.0);
    FragColor = vec4(col, float(id));
}
