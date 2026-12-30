#version 330 core
out vec4 FragColor;
uniform sampler2D hdrScene;
uniform float exposureEV;
uniform int tone;
uniform bool ditherOutput;
uniform bool gray; // Show one stored value as it is.

vec3 mapToDisplay(vec3 x)
{
    // PostSettings::Tone. The Narkowicz fit is not a full ACES color transform.
    if (tone == 1)
        return clamp(x*(2.51*x+0.03) / (x*(2.43*x+0.59)+0.14), 0.0, 1.0);
    if (tone == 2) return min(x, vec3(1.0));
    return x / (1.0+x);
}

void main()
{
    vec4 sampleHDR = texelFetch(hdrScene, ivec2(gl_FragCoord.xy), 0);
    if (gray) { FragColor = vec4(sampleHDR.rrr, 1.0); return; }
    vec3 exposed = max(sampleHDR.rgb, vec3(0.0)) * exp2(exposureEV);
    // Match the existing SDR display convention exactly once.
    vec3 display = pow(mapToDisplay(exposed), vec3(1.0 / 2.2));
    if (ditherOutput && sampleHDR.a > 0.5) {
        // Interleaved Gradient Noise (Jimenez). Stochastic rounding in display
        // space, fixed to pixels and shared by RGB to keep neutral grays neutral.
        vec2 pixel = floor(gl_FragCoord.xy);
        float threshold = fract(52.9829189 * fract(dot(pixel, vec2(0.06711056, 0.00583715))));
        // Inverse triangular CDF. Unlike uniform stochastic rounding, its
        // variance stays constant even when a gradient crosses an integer.
        float u = 2.0 * threshold - 1.0;
        float triangular = sign(u) * (1.0 - sqrt(1.0 - abs(u)));
        vec3 code = clamp(display, 0.0, 1.0) * 255.0;
        // Keep one-sided rounding at the endpoints to avoid lifting black.
        vec3 interior = step(vec3(0.5), code) * step(code, vec3(254.5));
        // Leave a small margin for fixed-point rounding at half-code ties.
        vec3 bias = mix(vec3(threshold), vec3(0.5 + clamp(triangular, -0.90, 0.90)), interior);
        display = clamp(floor(code + bias), 0.0, 255.0) / 255.0;
    }
    FragColor = vec4(display, 1.0);
}
