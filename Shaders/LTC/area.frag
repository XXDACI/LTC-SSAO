#version 330 core

in vec3 vWorldPos, vNormal;
uniform bool drawModel;
out vec4 FragColor;

uniform bool drawEmitter;

uniform vec3 diffuseColor;
uniform vec3 specularColor;

uniform vec3  cameraPos;
const int MAX_EDGES = 32; // AreaLight::MaxVertices
const int CAP = MAX_EDGES + 4; // At most one new vertex per convex half-space cut, and one slot to read ahead.
uniform vec3 lightCorners[MAX_EDGES];
uniform int lightCount;
uniform bool starLight;
uniform vec3 lightCenter;
uniform float lightIntensity;
uniform vec3 lightColor;
uniform float roughness;
uniform bool  twoSided;

uniform sampler2D ltc_mat;
uniform sampler2D ltc_mag, ltc_schlick;
uniform bool refineReflection;

uniform bool usePbr, flipGreen, useFresnel;
uniform int mapMask;
uniform sampler2D baseTex, normalTex, roughTex, metalTex, aoTex, heightTex;
uniform vec3 baseTint;
uniform float albedoGain;
uniform float metallic, dielectricF0, ambient, normalStrength, heightScale;
uniform vec2 tileUV, offsetUV;

// Depth of the model as seen from each shadow point on the light.
const int MAX_POINTS = 64; // AreaLight::MaxShadowPoints
struct LightPoint {
    mat4 matrix;
    vec4 eye; // xyz = position on the light, w = size of a texel at distance one.
};
layout(std140) uniform LightPoints { LightPoint points[MAX_POINTS]; };
uniform int shadowPoints; // 0 = no shadows.
uniform sampler2DArrayShadow shadowMaps; // Compares.
uniform sampler2DArray shadowDepth; // The same maps, but returns the depth.
uniform float shadowBias;
uniform float pointSpacing; // Typical distance between neighbouring points.
uniform vec3 patchU, patchV; // Edges of the piece of light around each point.
uniform vec4 lightSphere, modelSphere; // Bounds, xyz = center, w = radius.

// 1 = point i of the light is visible from P, 0 = the model is in the way.
float Visibility(int i, vec3 P, vec3 face)
{
    mat4 lightMatrix = points[i].matrix;
    float shadowOffset = shadowBias * points[i].eye.w;
    float range = (lightMatrix * vec4(P, 1.0)).w;
    if (range <= 0.0) return 1.0;
    // Lift the point off its own surface by a few texels, measured at its distance.
    vec4 q = lightMatrix * vec4(P + face * (shadowOffset * range), 1.0);
    vec3 uv = q.xyz / q.w * 0.5 + 0.5;
    // The map covers the whole model. Nothing outside it can block the light.
    if (any(lessThan(uv.xy, vec2(0.0))) || any(greaterThan(uv.xy, vec2(1.0)))) return 1.0;
    return texture(shadowMaps, vec4(uv.xy, float(i), min(uv.z, 1.0))); // One level, so derivatives never matter.
}

// Evenly spread positions on a unit square around zero. Each n gives another one.
vec2 Spread(int n)
{
    return fract(vec2(0.7548777, 0.5698403) * float(n) + 0.5) - 0.5;
}

// How much of the piece of light around point i is visible from P. This turns
// the hard edge of one depth map into a ramp that reaches the next one.
float PatchVisibility(int i, vec3 P, vec3 face)
{
    const int SEARCH = 8, FILTER = 16; // Constant counts, so the loops unroll.
    mat4 lightMatrix = points[i].matrix;
    vec3 eye = points[i].eye.xyz;
    float range = (lightMatrix * vec4(P, 1.0)).w;
    if (range <= 0.0) return 1.0;
    P += face * (shadowBias * points[i].eye.w * range);
    vec4 q = lightMatrix * vec4(P, 1.0);
    vec4 stepU = lightMatrix * vec4(patchU, 0.0);
    vec4 stepV = lightMatrix * vec4(patchV, 0.0);
    // Depth on the plane of the surface while the lookup moves sideways.
    vec2 tilt = vec2(dot(face, patchU), dot(face, patchV)) / dot(face, P - eye);
    // Stored depth = A + B / distance.
    float B = (lightMatrix * vec4(eye, 1.0)).z;
    float A = (q.z - B) / q.w;
    float own = q.z / q.w - A;

    // Edge width = piece of light * k, k = surface to blocker / blocker to light.
    // Search as wide as the nearest possible blocker needs, then average k.
    float widest = max((-1.0 - A) / own - 1.0, 0.0);
    float sum = 0.0, blockers = 0.0, ahead = widest;
    for (int j = 0; j < SEARCH; ++j) {
        vec2 s = j == 0 ? vec2(0.0) : widest * Spread(i * SEARCH + j);
        vec4 p = q + s.x * stepU + s.y * stepV;
        float limit = min(A + B * max(1.0 + dot(tilt, s), 0.0) / p.w, 1.0); // 1: nothing drawn there.
        float depth = 2.0 * texture(shadowDepth, vec3(p.xy / p.w * 0.5 + 0.5, float(i))).r - 1.0;
        if (depth < limit) {
            float k = max((depth - A) / own - 1.0, 0.0);
            if (j == 0) ahead = k; // Straight towards the point.
            sum += k;
            blockers += 1.0;
        }
    }
    if (blockers == 0.0) return 1.0;

    // A map stores the front of the model, but its outline casts the edge. That
    // lies closer to the surface, so the average is a little too wide.
    float k = 0.8 * sum / blockers;
    // A blocker much closer than the average touches the surface. Keep that edge sharp.
    k = mix(min(ahead, k), k, smoothstep(0.2, 0.6, ahead / max(k, 1e-6)));
    float lit = 0.0;
    for (int j = 0; j < FILTER; ++j) {
        vec2 s = k * Spread(i * FILTER + j);
        vec4 p = q + s.x * stepU + s.y * stepV;
        float limit = A + B * max(1.0 + dot(tilt, s), 0.0) / p.w;
        lit += texture(shadowMaps, vec4(p.xy / p.w * 0.5 + 0.5, float(i), min(limit * 0.5 + 0.5, 1.0)));
    }
    return lit / float(FILTER);
}

// Light arriving from direction v under a clamped cosine lobe. All points share
// the plane of the light, so its own cosine is the same factor over length(v).
float Lobe(vec3 v)
{
    float d2 = dot(v, v);
    return max(v.z, 0.0) / (d2 * d2);
}

// False when no line from P to the light can touch the model. At fraction t of
// the way, such lines lie within t * lightSphere.w of the line to the center.
bool MayBeShadowed(vec3 P)
{
    vec3 a = P - modelSphere.xyz, b = lightSphere.xyz - P;
    float A = dot(b, b) - lightSphere.w * lightSphere.w;
    if (A <= 0.0) return true;
    float B = dot(a, b) - modelSphere.w * lightSphere.w;
    float t = clamp(-B / A, 0.0, 1.0);
    return length(a + t * b) <= modelSphere.w + t * lightSphere.w;
}

// The unblocked fraction of the light. x = diffuse, y = specular.
// A bright direction counts more, so both lobes weight the points themselves.
vec2 SoftShadow(vec3 P, vec3 face, mat3 worldToLocal, mat3 Minv)
{
    if (shadowPoints == 0 || !MayBeShadowed(P)) return vec2(1.0);
    if (shadowPoints == 1) return vec2(Visibility(0, P, face)); // One hard edge.
    vec2 lit = vec2(0.0), total = vec2(0.0);
    float plain = 0.0;
    for (int i = 0; i < shadowPoints; ++i) {
        vec3 toLight = points[i].eye.xyz - P;
        if (dot(toLight, face) <= 0.0) continue;
        float v = PatchVisibility(i, P, face);
        plain += v;
        vec3 L = worldToLocal * toLight;
        if (L.z <= 0.0) continue;
        vec2 w = vec2(Lobe(L), Lobe(Minv * L));
        lit += v * w;
        total += w;
    }
    // Without a usable weight, every point counts the same.
    float diffuse = total.x > 0.0 ? lit.x / total.x : plain / float(shadowPoints);
    return vec2(diffuse, total.y > 0.0 ? lit.y / total.y : diffuse);
}

bool mapped(int bit) { return (mapMask & bit) != 0; }

// WIC rows start at the top. UV increases towards +X and +Z in world space.
// A white height texel lies on the surface. Black is deepest.
vec2 Parallax(vec2 uv, vec3 view, vec2 dx, vec2 dy)
{
    float fade = smoothstep(0.025, 0.16, view.y);
    if (!mapped(32) || heightScale <= 0.0 || fade == 0.0) return uv;
    int layers = int(mix(48.0, 14.0, view.y));
    float stepDepth = 1.0 / float(layers);
    vec2 delta = view.xz * (heightScale * fade * stepDepth / max(view.y, 0.12));
    float depth = 0.0;
    float gap = 1.0 - textureGrad(heightTex, uv, dx, dy).r;
    if (gap <= 0.0) return uv;
    // Preserve the unwarped derivatives across the divergent march.
    for (int i=0; i<layers; ++i) {
        float previous = gap;
        uv -= delta;
        depth += stepDepth;
        gap = 1.0 - textureGrad(heightTex,uv,dx,dy).r - depth;
        if (gap <= 0.0)
            return uv + delta * clamp(-gap / max(previous-gap,1e-6),0.0,1.0);
    }
    return uv;
}

vec3 DecodeColor(vec3 c)
{
    return mix(c/12.92, pow((c+0.055)/1.055,vec3(2.4)),greaterThan(c,vec3(.04045)));
}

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

vec2 LTC_Evaluate(mat3 worldToLocal, vec3 P, mat3 Minv, vec4 extra, float weight, out float schlick)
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
        if (!drawModel && below) count = ClipAbove(0, count, 1);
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

void main()
{
    vec3 emission = ToLinear(lightColor) * lightIntensity;
    if (drawEmitter)
    {
        vec3 col = (twoSided || gl_FrontFacing) ? emission : vec3(0.0);
        // The HDR alpha channel masks uniform emitters out of floor dithering.
        FragColor = vec4(col, 0.0);
        return;
    }

    vec3 P = vWorldPos;
    vec3 N = vec3(0.0, 1.0, 0.0);
    vec3 face = N;
    if (drawModel) {
        // Orient the entire visible face consistently. Flipping a smooth
        // normal per pixel produces bright seams at grazing angles.
        face = normalize(cross(dFdx(P), dFdy(P)));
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
    bool refine = usePbr && useFresnel && refineReflection;
    float variance = 0.0;
    float surfaceRoughness = roughness;
    vec3 diffuse = ToLinear(diffuseColor);
    vec3 f0 = ToLinear(specularColor);
    float indirect = 0.0;
    if (drawModel) {
        // Uniform dielectric preview independent of floor textures and UVs.
        diffuse = DecodeColor(baseTint);
        f0 = vec3(0.04);
    } else if (usePbr) {
        vec2 tc = P.xz * tileUV / 4.0 + offsetUV;
        vec2 dx = dFdx(tc), dy = dFdy(tc);
        tc = Parallax(tc, V, dx, dy);
        vec3 base = DecodeColor(baseTint);
        if (mapped(1)) {
            // Hardware already decoded sRGB. Scale all channels together so the
            // hue is preserved and the largest reflectance stays at most one.
            vec3 texel = textureGrad(baseTex, tc, dx, dy).rgb;
            float peak = max(texel.r, max(texel.g, texel.b));
            float gain = max(1.0, albedoGain);
            base *= texel * (gain / (1.0 + (gain - 1.0) * peak));
        }
        if (mapped(2) && normalStrength > 0.0) {
            vec3 n = textureGrad(normalTex, tc, dx, dy).xyz * 2.0 - 1.0;
            if (refine) {
                // A mip averages directions. Renormalizing alone loses their spread.
                vec2 sz = vec2(textureSize(normalTex,0));
                float footprint = max(length(dx*sz), length(dy*sz));
                float len2 = clamp(dot(n,n), 1e-4, 1.0);
                // Ignore small RGB8 encoding errors and preserve magnified detail.
                float spread = max(0.0, 1.0-len2-0.01) / len2;
                variance = min(0.1, spread * normalStrength * normalStrength)
                         * smoothstep(1.0,4.0,footprint);
            }
            n.xy *= normalStrength;
            // Right-handed tangent frame: T=+X, B=-Z, geometric normal=+Y.
            N = normalize(vec3(n.x, max(n.z,0.001), flipGreen ? n.y : -n.y));
        }
        if (mapped(4))
            surfaceRoughness = clamp(textureGrad(roughTex, tc, dx, dy).r + roughness - 0.5, 0.02, 1.0);
        if (variance > 0.0) {
            float alpha = surfaceRoughness * surfaceRoughness;
            surfaceRoughness = sqrt(sqrt(min(1.0, alpha*alpha + variance)));
        }
        float metal = mapped(8) ? textureGrad(metalTex, tc, dx, dy).r : metallic;
        diffuse = (1.0-metal) * base;
        // F0 is the normal-incidence color, not the integrated specular weight.
        f0 = mix(vec3(dielectricF0), base, metal);
        indirect = ambient * (mapped(16) ? textureGrad(aoTex, tc, dx, dy).r : 1.0);
    }

    float ndv = clamp(dot(N, V), 0.0, 1.0);
    float theta = acos(ndv);

    // Legacy 64x64 tables: linear view angle, not sqrt(1 - NdotV).
    // GLSL matrix arguments are columns. The first one is (1, 0, G).
    vec2 uv = vec2(surfaceRoughness, theta / (0.5 * pi));
    uv = uv * LUT_SCALE + LUT_BIAS;

    vec4 t = texture(ltc_mat, uv);

    // At a mirror finish both lobes coincide. Ease into the fitted 30/70
    // mixture as roughness increases, avoiding an arbitrary tangent at N=V.
    float weight = refine ? 0.7 * smoothstep(0.20,0.55,surfaceRoughness)
                                * smoothstep(0.0,0.6,theta) : 0.0;
    vec4 extra = weight > 0.0 ? textureLod(ltc_schlick,uv,0.0) : vec4(0.0);
    float schlick;
    mat3 worldToLocal = LocalFrame(N, V);
    vec2 terms = LTC_Evaluate(worldToLocal, P, unpackLtc(t), extra, weight, schlick);
    // R = original amplitude, G = Schlick-weighted amplitude on the same grid.
    vec2 amp = texture(ltc_mag, uv).rg;
    // LTC assumes nothing blocks the light. Ambient fill keeps its own path.
    // A lobe narrower than the gaps between the points would show each of them,
    // so the weights use a lobe at least that wide.
    float gap = pointSpacing / length(lightCenter - P);
    vec2 wide = vec2(clamp(sqrt(gap), surfaceRoughness, 1.0), theta / (0.5 * pi));
    vec2 shadow = SoftShadow(P, drawModel ? N : face, worldToLocal, // Smooth like the light, or single triangles turn black.
                             unpackLtc(texture(ltc_mat, wide * LUT_SCALE + LUT_BIAS)));
    terms *= shadow;
    schlick *= shadow.y;
    vec3 col;
    if (usePbr && useFresnel) {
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

    FragColor = vec4(col, surfaceTag);
}
