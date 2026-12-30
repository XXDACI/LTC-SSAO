// Reads the materials. Needs the triangle: derivatives, UV and textures.
uniform float roughness;
uniform bool flipGreen;
uniform int mapMask;
uniform sampler2D baseTex, normalTex, roughTex, metalTex, aoTex, heightTex;
uniform vec3 baseTint;
uniform float albedoGain;
uniform float metallic, dielectricF0, normalStrength, heightScale;
uniform vec2 tileUV, offsetUV;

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

vec3 ModelNormal(vec3 P, vec3 smoothNormal, vec3 eye)
{
    // Orient the entire visible face consistently. Flipping a smooth
    // normal per pixel produces bright seams at grazing angles.
    vec3 face = normalize(cross(dFdx(P), dFdy(P)));
    vec3 N = dot(smoothNormal, smoothNormal) > 1e-10 ? normalize(smoothNormal) : face;
    if (dot(face, N) < 0.0) N = -N;
    return dot(eye - P, N) <= 0.0 ? face : N;
}

Surface ModelSurface(vec3 N)
{
    // Uniform dielectric preview independent of floor textures and UVs.
    return Surface(true, N, DecodeColor(baseTint), 0.0, roughness, 0.04, 1.0);
}

Surface FloorSurface(vec3 P, vec3 V)
{
    Surface s = Surface(false, vec3(0.0, 1.0, 0.0), vec3(0.0), 0.0, roughness, 0.0, 1.0);
    if (!usePbr) return s;
    vec2 tc = P.xz * tileUV / 4.0 + offsetUV;
    vec2 dx = dFdx(tc), dy = dFdy(tc);
    tc = Parallax(tc, V, dx, dy);
    s.base = DecodeColor(baseTint);
    if (mapped(1)) {
        // Hardware already decoded sRGB. Scale all channels together so the
        // hue is preserved and the largest reflectance stays at most one.
        vec3 texel = textureGrad(baseTex, tc, dx, dy).rgb;
        float peak = max(texel.r, max(texel.g, texel.b));
        float gain = max(1.0, albedoGain);
        s.base *= texel * (gain / (1.0 + (gain - 1.0) * peak));
    }
    float variance = 0.0;
    if (mapped(2) && normalStrength > 0.0) {
        vec3 n = textureGrad(normalTex, tc, dx, dy).xyz * 2.0 - 1.0;
        if (useFresnel && refineReflection) {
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
        s.normal = normalize(vec3(n.x, max(n.z,0.001), flipGreen ? n.y : -n.y));
    }
    if (mapped(4))
        s.roughness = clamp(textureGrad(roughTex, tc, dx, dy).r + roughness - 0.5, 0.02, 1.0);
    if (variance > 0.0) {
        float alpha = s.roughness * s.roughness;
        s.roughness = sqrt(sqrt(min(1.0, alpha*alpha + variance)));
    }
    s.metallic = mapped(8) ? textureGrad(metalTex, tc, dx, dy).r : metallic;
    s.f0 = dielectricF0;
    if (mapped(16)) s.ao = textureGrad(aoTex, tc, dx, dy).r;
    return s;
}
