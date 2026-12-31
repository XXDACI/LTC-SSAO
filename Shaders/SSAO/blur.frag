#version 330 core

// Averages out the 8 x 8 dot pattern of ssao.frag without mixing across edges.
// Runs twice, along x and then along y. Much cheaper than all 81 pixels at once.
uniform sampler2D gNormal, gMaterial, gDepth;
uniform sampler2D occlusion;
uniform mat4 view;
uniform float radius; // Same as in ssao.frag.
uniform float strength; // 1 = as counted.
uniform bool vertical;
out float openness;

#include "../LTC/surface.glsl"
#include "../LTC/gbuffer.glsl"

void main()
{
    ivec2 pixel = ivec2(gl_FragCoord.xy);
    int id = SurfaceId(texelFetch(gMaterial, pixel, 0));
    if (id == 0) { openness = 1.0; return; }

    ivec2 size = textureSize(gDepth, 0);
    vec3 P = ViewPosition(gl_FragCoord.xy, vec2(size), texelFetch(gDepth, pixel, 0).r);
    vec3 normal = id == 2 ? DecodeNormal(texelFetch(gNormal, pixel, 0).rg) : vec3(0.0, 1.0, 0.0);
    vec3 N = mat3(view) * normal;

    float sum = 0.0, total = 0.0;
    for (int i = -4; i <= 4; ++i) {
        ivec2 q = pixel + (vertical ? ivec2(0, i) : ivec2(i, 0));
        if (any(lessThan(q, ivec2(0))) || any(greaterThanEqual(q, size))) continue;
        if (SurfaceId(texelFetch(gMaterial, q, 0)) != id) continue;
        // The same surface goes on where the neighbor lies on the plane of this pixel and faces the same way.
        vec3 Q = ViewPosition(vec2(q) + 0.5, vec2(size), texelFetch(gDepth, q, 0).r);
        float w = 1.0 - smoothstep(0.05, 0.1, abs(dot(N, Q - P)) / radius);
        if (id == 2) w *= smoothstep(0.7, 0.9, dot(normal, DecodeNormal(texelFetch(gNormal, q, 0).rg)));
        // Half weight at both ends, so each of the 8 steps of the pattern counts once.
        if (abs(i) == 4) w *= 0.5;
        sum += w * texelFetch(occlusion, q, 0).r;
        total += w;
    }
    // This pixel itself always counts. The power leaves open places open.
    openness = pow(max(sum / total, 0.0001), strength);
}
