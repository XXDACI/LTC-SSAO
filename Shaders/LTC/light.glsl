// Shades one surface with the area light.
#include "shadow.glsl"

uniform vec3 diffuseColor;
uniform vec3 specularColor;

const int MAX_EDGES = 32; // AreaLight::MaxVertices
const int CAP = MAX_EDGES + 4; // At most one new vertex per convex half-space cut, and one slot to read ahead.
uniform vec3 lightCorners[MAX_EDGES];
uniform int lightCount;
uniform bool starLight;
uniform vec3 lightCenter;
uniform float lightIntensity;
uniform vec3 lightColor;
uniform bool  twoSided;

uniform sampler2D ltc_mat;
uniform sampler2D ltc_mag, ltc_schlick;
uniform float ambient;

const float LUT_SIZE  = 64.0;
const float LUT_SCALE = (LUT_SIZE - 1.0) / LUT_SIZE;
const float LUT_BIAS  = 0.5 / LUT_SIZE;
const float pi = 3.14159265;
const float gamma = 2.2;

vec3 PowVec3(vec3 v, float p)
{
    return vec3(pow(v.x, p), pow(v.y, p), pow(v.z, p));
}

vec3 ToLinear(vec3 v) { return PowVec3(v, gamma); }

// Each directed arc contributes its angle times the z component of its
// unit normal. atan handles long arcs without dividing by sin(acos(dot)).
float IntegrateEdge(vec3 u, vec3 v)
{
    vec3 axis = cross(u, v);
    float s = length(axis);
    if (s == 0.0) return 0.0;
    return (axis.z / s) * atan(s, dot(u, v));
}

// The polygon lives in one global array and is cut in place. Passing arrays to
// functions copies every slot for every pixel, even for a light with four corners.
// The first half holds the light, the second half its warped copy.
vec3 poly[2 * CAP];

// Convex polygon clipping in direction space. The real surface hemisphere
// and the transformed cosine hemisphere are different half-spaces.
// Clip in world Y for the floor and in local Z for the two cosine domains.
int ClipAbove(int first, int count, int axis)
{
    int size = 0;
    vec3 a = poly[first + count - 1];
    vec3 b = poly[first];
    for (int i = 0; i < count; ++i)
    {
        vec3 next = poly[first + i + 1]; // Read before a cut can overwrite it.
        if ((a[axis] < 0.0 && b[axis] > 0.0) || (a[axis] > 0.0 && b[axis] < 0.0))
        {
            vec3 hit = mix(a, b, a[axis] / (a[axis] - b[axis]));
            hit[axis] = 0.0;
            poly[first + size++] = hit;
        }
        if (b[axis] >= 0.0) poly[first + size++] = b;
        a = b;
        b = next;
    }
    return size;
}

float IntegratePolygon(int first, int count)
{
    if (count < 3) return 0.0;
    float sum = 0.0;
    vec3 prev = normalize(poly[first + count - 1]);
    for (int i = 0; i < count; ++i)
    {
        float len = length(poly[first + i]);
        if (len == 0.0) return 0.0;
        vec3 point = poly[first + i] / len;
        sum += IntegrateEdge(prev, point);
        prev = point;
    }
    return (twoSided ? abs(sum) : max(0.0, sum)) / (2.0 * pi);
}

mat3 unpackLtc(vec4 t)
{
    return mat3(vec3(1,0,t.y), vec3(0,t.z,0), vec3(t.w,0,t.x));
}

float coverage(float tilt)
{
    // Projected overlap of the real and warped hemispheres.
    return 0.5 * (1.0 + inversesqrt(1.0 + tilt * tilt));
}

float integrateWarp(int count, mat3 inv)
{
    for (int i = 0; i < count; ++i) poly[CAP + i] = inv * poly[i];
    int size = ClipAbove(CAP, count, 2);
    return IntegratePolygon(CAP, size);
}

// Tangent space with the view direction in its XZ plane.
mat3 LocalFrame(vec3 N, vec3 V)
{
    vec3 tangent = V - N * dot(V, N);
    vec3 axis = abs(N.z) < 0.95 ? vec3(0,0,1) : vec3(0,1,0);
    vec3 T1 = length(tangent) < 1e-5 ? normalize(cross(N,axis)) : normalize(tangent);
    return transpose(mat3(T1, cross(N, T1), N));
}

vec2 LTC_Evaluate(mat3 worldToLocal, vec3 P, mat3 Minv, vec4 extra, float weight, bool horizon, out float schlick)
{
    schlick = 0.0;
    // Reject the non-emitting half-space geometrically. Roundoff in a nearly
    // cancelling polygon integral can otherwise light a few black pixels.
    // Use three outer tips for the non-convex star, matching the panel winding.
    int stepIndex = starLight ? 2 : 1;
    vec3 front = cross(lightCorners[2 * stepIndex] - lightCorners[0],
                       lightCorners[stepIndex] - lightCorners[0]);
    if (!twoSided && dot(front, P - lightCorners[0]) <= 0.0) return vec2(0.0);
    // Each star sector is a convex quad: center, inner, tip, inner.
    // Cut each separately so even a split silhouette needs no artificial bridges.
    vec2 terms = vec2(0.0);
    int pieces = starLight ? 5 : 1;
    for (int part = 0; part < pieces; ++part) {
        int count = starLight ? 4 : lightCount;
        bool below = false;
        for (int i = 0; i < count; ++i) {
            vec3 point = lightCorners[i];
            if (starLight) {
                int index = (2*part + i + 8) % 10;
                point = i == 0 ? lightCenter : lightCorners[index];
            }
            poly[i] = point - P;
            below = below || poly[i].y < 0.0;
        }
        // World Y is a geometric horizon only for the horizontal floor.
        // For an OBJ, clip against its local normal below, even on vertical faces.
        if (horizon && below) count = ClipAbove(0, count, 1);
        if (count < 3) continue;
        bool tiltedBelow = false;
        for (int i = 0; i < count; ++i) {
            poly[i] = worldToLocal * poly[i];
            tiltedBelow = tiltedBelow || poly[i].z < 0.0;
        }
        if (tiltedBelow) count = ClipAbove(0, count, 2);
        if (count < 3) continue;
        terms.y += integrateWarp(count, Minv);
        if (weight > 0.0)
            schlick += integrateWarp(count, unpackLtc(extra)) / coverage(extra.y);
        terms.x += IntegratePolygon(0, count);
    }
    return terms;
}

// P is the point in world space, V the unit direction to the camera.
vec3 Shade(Surface s, vec3 P, vec3 V)
{
    vec3 emission = ToLinear(lightColor) * lightIntensity;
    bool pbr = s.model || usePbr;
    bool fresnel = s.model || (usePbr && useFresnel);
    bool refine = s.model || (fresnel && refineReflection);
    vec3 diffuse = pbr ? (1.0 - s.metallic) * s.base : ToLinear(diffuseColor);
    // F0 is the normal-incidence color, not the integrated specular weight.
    vec3 f0 = pbr ? mix(vec3(s.f0), s.base, s.metallic) : ToLinear(specularColor);
    float indirect = s.model || !usePbr ? 0.0 : ambient * s.ao;

    float ndv = clamp(dot(s.normal, V), 0.0, 1.0);
    float theta = acos(ndv);

    // Legacy 64x64 tables: linear view angle, not sqrt(1 - NdotV).
    // GLSL matrix arguments are columns. The first one is (1, 0, G).
    vec2 uv = vec2(s.roughness, theta / (0.5 * pi));
    uv = uv * LUT_SCALE + LUT_BIAS;

    vec4 t = texture(ltc_mat, uv);

    // At a mirror finish both lobes coincide. Ease into the fitted 30/70
    // mixture as roughness increases, avoiding an arbitrary tangent at N=V.
    float weight = refine ? 0.7 * smoothstep(0.20,0.55,s.roughness)
                                * smoothstep(0.0,0.6,theta) : 0.0;
    vec4 extra = weight > 0.0 ? textureLod(ltc_schlick,uv,0.0) : vec4(0.0);
    float schlick;
    mat3 worldToLocal = LocalFrame(s.normal, V);
    vec2 terms = LTC_Evaluate(worldToLocal, P, unpackLtc(t), extra, weight, !s.model, schlick);
    // R = original amplitude, G = Schlick-weighted amplitude on the same grid.
    vec2 amp = texture(ltc_mag, uv).rg;
    // LTC assumes nothing blocks the light. Ambient fill keeps its own path.
    // A lobe narrower than the gaps between the points would show each of them,
    // so the weights use a lobe at least that wide.
    float gap = pointSpacing / length(lightCenter - P);
    vec2 wide = vec2(clamp(sqrt(gap), s.roughness, 1.0), theta / (0.5 * pi));
    // Smooth normals like the light, or single triangles turn black.
    vec2 shadow = SoftShadow(P, s.model ? s.normal : vec3(0.0, 1.0, 0.0), worldToLocal,
                             unpackLtc(texture(ltc_mat, wide * LUT_SCALE + LUT_BIAS)));
    terms *= shadow;
    schlick *= shadow.y;
    vec3 col;
    if (fresnel) {
        vec3 kS = clamp(f0 * amp.r + (1.0 - f0) * amp.g, 0.0, 1.0);
        float mass = coverage(t.y);
        vec3 energy = kS * mass;
        vec3 spec = kS * terms.y;
        if (refine) {
            // The (1-V.H)^5 term favors different light directions than F=1.
            // Both mixture components integrate to one over the upper hemisphere.
            vec3 tail = (1.0-f0) * amp.g;
            spec = f0 * amp.r * terms.y + tail * mix(terms.y / mass, schlick, weight);
            energy = f0 * amp.r * mass + tail;
        }
        vec3 kD = diffuse * (1.0 - energy);
        col = emission * (kD * terms.x + spec) + kD * indirect;
    } else {
        float spec = terms.y * amp.r;
        col = emission * (diffuse * terms.x + f0 * spec) + diffuse * indirect;
    }
    return col;
}
