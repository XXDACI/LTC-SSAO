#version 330 core

// Averages out the 4 x 4 dot pattern of ssao.frag without mixing across edges.
uniform sampler2D gNormal, gMaterial, gDepth;
uniform sampler2D occlusion;
uniform mat4 view;
uniform float radius; // Same as in ssao.frag.
uniform float strength; // 1 = as counted.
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
    for (int y = -2; y <= 2; ++y) for (int x = -2; x <= 2; ++x) {
        ivec2 q = pixel + ivec2(x, y);
        if (any(lessThan(q, ivec2(0))) || any(greaterThanEqual(q, size))) continue;
        if (SurfaceId(texelFetch(gMaterial, q, 0)) != id) continue;
        // The same surface goes on where the neighbor lies on the plane of this pixel and faces the same way.
        vec3 Q = ViewPosition(vec2(q) + 0.5, vec2(size), texelFetch(gDepth, q, 0).r);
        float w = 1.0 - smoothstep(0.05, 0.1, abs(dot(N, Q - P)) / radius);
        if (id == 2) w *= smoothstep(0.7, 0.9, dot(normal, DecodeNormal(texelFetch(gNormal, q, 0).rg)));
        // Half weight on the rim, so each of the 16 turns counts once.
        w *= (abs(x) == 2 ? 0.5 : 1.0) * (abs(y) == 2 ? 0.5 : 1.0);
        sum += w * texelFetch(occlusion, q, 0).r;
        total += w;
    }
    // This pixel itself always counts. The power leaves open places open.
    openness = pow(max(sum / total, 0.0001), strength);
}
