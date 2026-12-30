#version 330 core

in vec3 vWorldPos, vNormal;
uniform bool drawModel;
out vec4 FragColor;

uniform bool drawEmitter;

uniform vec3 diffuseColor;
uniform vec3 specularColor;

uniform vec3  cameraPos;
const int MAX_EDGES = 32; // AreaLight::MaxVertices
const int CAP = MAX_EDGES + 3; // At most one new vertex per convex half-space cut.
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

// Depth of the model as seen from the center of the light.
uniform bool useShadow;
uniform sampler2DShadow shadowMap;
uniform mat4 lightMatrix;
uniform float shadowOffset;

// 1 = the center of the light is visible from P, 0 = the model is in the way.
float Visibility(vec3 P, vec3 face)
{
    if (!useShadow) return 1.0;
    float range = (lightMatrix * vec4(P, 1.0)).w;
    if (range <= 0.0) return 1.0;
    // Lift the point off its own surface by a few texels, measured at its distance.
    vec4 q = lightMatrix * vec4(P + face * (shadowOffset * range), 1.0);
    vec3 uv = q.xyz / q.w * 0.5 + 0.5;
    // The map covers the whole model. Nothing outside it can block the light.
    if (any(lessThan(uv.xy, vec2(0.0))) || any(greaterThan(uv.xy, vec2(1.0)))) return 1.0;
    return textureLod(shadowMap, vec3(uv.xy, min(uv.z, 1.0)), 0.0);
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

// Convex polygon clipping in direction space. The real surface hemisphere
// and the transformed cosine hemisphere are different half-spaces.
// Clip in world Y for the floor and in local Z for the two cosine domains.
int ClipAbove(inout vec3 p[CAP], int count, int axis)
{
    vec3 clipped[CAP];
    int size = 0;
    vec3 a = p[count - 1];
    for (int i = 0; i < count; ++i)
    {
        vec3 b = p[i];
        if ((a[axis] < 0.0 && b[axis] > 0.0) || (a[axis] > 0.0 && b[axis] < 0.0))
        {
            vec3 hit = mix(a, b, a[axis] / (a[axis] - b[axis]));
            hit[axis] = 0.0;
            clipped[size++] = hit;
        }
        if (b[axis] >= 0.0) clipped[size++] = b;
        a = b;
    }
    for (int i = 0; i < size; ++i) p[i] = clipped[i];
    return size;
}

float IntegratePolygon(inout vec3 p[CAP], int count)
{
    if (count < 3) return 0.0;
    for (int i = 0; i < count; ++i)
    {
        float len = length(p[i]);
        if (len == 0.0) return 0.0;
        p[i] /= len;
    }
    float sum = 0.0;
    vec3 prev = p[count - 1];
    for (int i = 0; i < count; ++i)
    {
        sum += IntegrateEdge(prev, p[i]);
        prev = p[i];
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

float integrateWarp(vec3 local[CAP], int count, mat3 inv)
{
    vec3 warped[CAP];
    for (int i = 0; i < count; ++i) warped[i] = inv * local[i];
    int size = ClipAbove(warped, count, 2);
    return IntegratePolygon(warped, size);
}

vec2 LTC_Evaluate(vec3 N, vec3 V, vec3 P, mat3 Minv, vec4 extra, float weight, out float schlick)
{
    schlick = 0.0;
    // Reject the non-emitting half-space geometrically. Roundoff in a nearly
    // cancelling polygon integral can otherwise light a few black pixels.
    // Use three outer tips for the non-convex star, matching the panel winding.
    int stepIndex = starLight ? 2 : 1;
    vec3 front = cross(lightCorners[2 * stepIndex] - lightCorners[0],
                       lightCorners[stepIndex] - lightCorners[0]);
    if (!twoSided && dot(front, P - lightCorners[0]) <= 0.0) return vec2(0.0);
    vec3 tangent = V - N * dot(V, N);
    vec3 axis = abs(N.z) < 0.95 ? vec3(0,0,1) : vec3(0,1,0);
    vec3 T1 = length(tangent) < 1e-5 ? normalize(cross(N,axis)) : normalize(tangent);
    mat3 worldToLocal = transpose(mat3(T1, cross(N, T1), N));
    // Each star sector is a convex quad: center, inner, tip, inner.
    // Cut each separately so even a split silhouette needs no artificial bridges.
    vec2 terms = vec2(0.0);
    int pieces = starLight ? 5 : 1;
    for (int part = 0; part < pieces; ++part) {
        int count = starLight ? 4 : lightCount;
        vec3 local[CAP];
        bool below = false;
        for (int i = 0; i < count; ++i) {
            vec3 point = lightCorners[i];
            if (starLight) {
                int index = (2*part + i + 8) % 10;
                point = i == 0 ? lightCenter : lightCorners[index];
            }
            local[i] = point - P;
            below = below || local[i].y < 0.0;
        }
        // World Y is a geometric horizon only for the horizontal floor.
        // For an OBJ, clip against its local normal below, even on vertical faces.
        if (!drawModel && below) count = ClipAbove(local, count, 1);
        if (count < 3) continue;
        bool tiltedBelow = false;
        for (int i = 0; i < count; ++i) {
            local[i] = worldToLocal * local[i];
            tiltedBelow = tiltedBelow || local[i].z < 0.0;
        }
        if (tiltedBelow) count = ClipAbove(local, count, 2);
        if (count < 3) continue;
        terms.y += integrateWarp(local, count, Minv);
        if (weight > 0.0)
            schlick += integrateWarp(local, count, unpackLtc(extra)) / coverage(extra.y);
        terms.x += IntegratePolygon(local, count);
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
    vec2 terms = LTC_Evaluate(N, V, P, unpackLtc(t), extra, weight, schlick);
    // R = original amplitude, G = Schlick-weighted amplitude on the same grid.
    vec2 amp = texture(ltc_mag, uv).rg;
    // LTC assumes nothing blocks the light. Ambient fill keeps its own path.
    vec3 direct = emission * Visibility(P, face);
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
        col = direct * (kD * terms.x + spec) + kD * indirect;
    } else {
        float spec = terms.y * amp.r;
        col = direct * (diffuse * terms.x + f0 * spec) + diffuse * indirect;
    }

    FragColor = vec4(col, surfaceTag);
}
