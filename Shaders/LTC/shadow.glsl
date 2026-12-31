// How much of the area light is visible from a point.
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
    const float MIN_WIDTH = 3.0; // Teeth stay visible at 2.
    mat4 lightMatrix = points[i].matrix;
    vec3 eye = points[i].eye.xyz;
    float range = (lightMatrix * vec4(P, 1.0)).w;
    if (range <= 0.0) return 1.0;
    P += face * (shadowBias * points[i].eye.w * range);
    vec4 q = lightMatrix * vec4(P, 1.0);
    vec4 stepU = lightMatrix * vec4(patchU, 0.0);
    vec4 stepV = lightMatrix * vec4(patchV, 0.0);
    // Depth on the plane of the surface while the lookup moves sideways.
    // Grazing light would tilt it past real blockers and leak in, so limit it.
    float drop = min(dot(face, P - eye), -0.1 * length(P - eye));
    vec2 tilt = vec2(dot(face, patchU), dot(face, patchV)) / drop;
    // Near a contact the edge is narrower than the texels of the map, which would
    // show as teeth. Lookups then also move along the map, over MIN_WIDTH texels.
    float texel = 2.0 * q.w / float(textureSize(shadowMaps, 0).x);
    float patchTexels = min(length(stepU.xy), length(stepV.xy)) / texel;
    mat3 rows = transpose(mat3(lightMatrix)); // Right and up of the light camera.
    vec2 texelTilt = vec2(dot(face, normalize(rows[0])), dot(face, normalize(rows[1])))
                   * points[i].eye.w * q.w / drop;
    // Stored depth = A + B / distance.
    float B = (lightMatrix * vec4(eye, 1.0)).z;
    float A = (q.z - B) / q.w;
    float own = q.z / q.w - A;

    // Edge width = piece of light * k, k = surface to blocker / blocker to light.
    // Search as wide as the nearest possible blocker needs, then average k.
    float widest = max((-1.0 - A) / own - 1.0, 0.0);
    float extra = max(MIN_WIDTH - widest * patchTexels, 0.0);
    float sum = 0.0, blockers = 0.0, ahead = widest;
    for (int j = 0; j < SEARCH; ++j) {
        vec2 s = j == 0 ? vec2(0.0) : widest * Spread(i * SEARCH + j);
        vec2 e = j == 0 ? vec2(0.0) : extra * Spread(i * SEARCH + (7 * j + 3) % SEARCH);
        vec4 p = q + s.x * stepU + s.y * stepV;
        p.xy += texel * e;
        float limit = min(A + B * max(1.0 + dot(tilt, s) + dot(texelTilt, e), 0.0) / p.w, 1.0); // 1: nothing drawn there.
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
    extra = max(MIN_WIDTH - k * patchTexels, 0.0);
    float lit = 0.0;
    for (int j = 0; j < FILTER; ++j) {
        vec2 s = k * Spread(i * FILTER + j);
        vec2 e = extra * Spread(i * FILTER + (7 * j + 3) % FILTER);
        vec4 p = q + s.x * stepU + s.y * stepV;
        p.xy += texel * e;
        float limit = A + B * max(1.0 + dot(tilt, s) + dot(texelTilt, e), 0.0) / p.w;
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
