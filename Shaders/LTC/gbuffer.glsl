// How a Surface is packed into the G-Buffer. Needs surface.glsl.

// Fold the sphere onto an octahedron and flatten it, so two numbers hold a direction.
vec2 EncodeNormal(vec3 n)
{
    n /= abs(n.x) + abs(n.y) + abs(n.z);
    if (n.z < 0.0)
        n.xy = (1.0 - abs(n.yx)) * vec2(n.x >= 0.0 ? 1.0 : -1.0, n.y >= 0.0 ? 1.0 : -1.0);
    return n.xy * 0.5 + 0.5;
}

vec3 DecodeNormal(vec2 e)
{
    e = e * 2.0 - 1.0;
    vec3 n = vec3(e, 1.0 - abs(e.x) - abs(e.y));
    float fold = max(-n.z, 0.0);
    n.xy += vec2(n.x >= 0.0 ? -fold : fold, n.y >= 0.0 ? -fold : fold);
    return normalize(n);
}

void Pack(Surface s, out vec4 base, out vec2 normal, out vec4 material)
{
    base = vec4(s.base, s.metallic);
    normal = EncodeNormal(s.normal);
    // The square root gives small F0 values finer steps.
    material = vec4(s.roughness, s.ao, sqrt(s.f0), (s.model ? 2.0 : 1.0) / 3.0);
}

// Two bits. 0 = background, 1 = floor, 2 = model. The same numbers tag the HDR alpha.
int SurfaceId(vec4 material) { return int(material.a * 3.0 + 0.5); }

Surface Unpack(vec4 base, vec2 normal, vec4 material)
{
    return Surface(SurfaceId(material) == 2, DecodeNormal(normal), base.rgb, base.a,
                   material.r, material.b * material.b, material.g);
}

uniform vec2 clipPlanes; // Near and far.
uniform vec2 halfView; // Half the view size at distance one.

// Position relative to the camera, -Z forward, from the pixel and its depth.
vec3 ViewPosition(vec2 pixel, vec2 viewport, float depth)
{
    float z = clipPlanes.x * clipPlanes.y / (clipPlanes.y - depth * (clipPlanes.y - clipPlanes.x));
    return vec3((2.0 * pixel / viewport - 1.0) * halfView * z, -z);
}
