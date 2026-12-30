// One visible point, everything the light needs to know about it.
struct Surface {
    bool model; // false = the floor.
    vec3 normal;
    vec3 base; // Linear color. Unused by the legacy floor.
    float metallic, roughness;
    float f0; // Reflectance of the part that is not metal.
    float ao; // Occlusion from the material map, for ambient light only.
};

uniform bool usePbr, useFresnel, refineReflection; // Floor switches. The model uses all three.
