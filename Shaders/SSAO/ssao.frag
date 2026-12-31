#version 330 core

// How much ambient light can reach each visible pixel. 1 = open, 0 = closed in.
// Only the G-Buffer is read, so the lights and the picture play no part.
uniform sampler2D gNormal, gMaterial, gDepth;
uniform mat4 view;
out float openness;

#include "../LTC/surface.glsl"
#include "../LTC/gbuffer.glsl"

const int SAMPLES = 32;
uniform float radius; // How far to look, in world units.

// Neighbors use different samples. Every 8 x 8 pixels repeat. Each 4 x 4 block
// already covers all directions evenly (Bayer order, 0 to 63).
int Order(ivec2 p)
{
    int x = p.x ^ p.y, y = p.y;
    return (x & 1) << 5 | (y & 1) << 4 | (x & 2) << 2 | (y & 2) << 1 | (x & 4) >> 1 | (y & 4) >> 2;
}

void main()
{
    ivec2 pixel = ivec2(gl_FragCoord.xy);
    int id = SurfaceId(texelFetch(gMaterial, pixel, 0));
    if (id == 0) { openness = 1.0; return; }

    vec2 size = vec2(textureSize(gDepth, 0));
    vec3 P = ViewPosition(gl_FragCoord.xy, size, texelFetch(gDepth, pixel, 0).r);
    // The depth knows nothing of the bumps in a floor map, so use the flat floor.
    vec3 N = mat3(view) * (id == 2 ? DecodeNormal(texelFetch(gNormal, pixel, 0).rg) : vec3(0.0, 1.0, 0.0));
    vec3 T = normalize(cross(abs(N.y) < 0.9 ? vec3(0.0, 1.0, 0.0) : vec3(1.0, 0.0, 0.0), N));
    vec3 B = cross(N, T);

    // One pixel covers this much depth. The stored depth cannot be finer than that.
    float slope = max(dot(N, normalize(-P)), 0.02);
    float pixelDepth = 2.0 * halfView.y / size.y * -P.z / slope;
    // The height and distance shift too. Otherwise each sample would draw its own hard outline.
    float order = float(Order(pixel));
    float turn = order / 64.0;
    vec2 shift = fract((order + 0.5) * vec2(0.7548777, 0.5698403));

    float blocked = 0.0;
    for (int i = 0; i < SAMPLES; ++i) {
        // Spread evenly over a half sphere on the surface, at mixed distances (golden ratio steps).
        float up = (float(i) + shift.x) / float(SAMPLES);
        float angle = 6.2831853 * (float(i) * 0.61803399 + turn);
        float reach = 0.1 + 0.9 * fract((float(i) + shift.y) * 0.7548777);
        vec3 side = sqrt(1.0 - up * up) * (cos(angle) * T + sin(angle) * B);
        vec3 S = P + radius * reach * (side + up * N);
        if (S.z > -clipPlanes.x) continue; // Behind the camera.

        ivec2 where = ivec2(floor((S.xy / (-S.z * halfView) * 0.5 + 0.5) * size));
        if (any(lessThan(where, ivec2(0))) || any(greaterThanEqual(where, ivec2(size)))) continue;
        float seen = -ViewPosition(vec2(where) + 0.5, size, texelFetch(gDepth, where, 0).r).z;
        // That depth grows with the square of the distance along the same surface.
        float allow = 0.02 * radius + pixelDepth * (S.z * S.z) / (P.z * P.z);
        // Something nearer than the sample hides it. Ignore things far in front of P.
        if (seen < -S.z - allow)
            blocked += 1.0 - smoothstep(radius, 2.0 * radius, -P.z - seen);
    }
    openness = 1.0 - blocked / float(SAMPLES);
}
