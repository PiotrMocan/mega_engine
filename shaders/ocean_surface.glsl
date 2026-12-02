// X: displacement, YZ: its analytic gradient. The six amplitudes sum to
// half the authored crest-to-trough height, independently of wavelength.
vec3 oceanSurface(vec2 position, float footprint, float horizonFade, vec4 waves, vec2 rotation)
{
    // Analytic wave slopes need no textures or per-frame mesh uploads. Filter
    // wavelengths smaller than a pixel to keep the distant sea from sparkling.
    const vec2 directions[6] = vec2[6](
        vec2(0.94, 0.342), vec2(-0.448, 0.894), vec2(0.707, -0.707),
        vec2(0.243, 0.970), vec2(-0.832, -0.555), vec2(0.981, -0.196));
    const float wavelengths[6] = float[6](18.0, 9.0, 4.2, 1.9, 0.8, 0.34);
    const float slopes[6] = float[6](0.085, 0.065, 0.055, 0.045, 0.035, 0.025);
    vec2 gradient = vec2(0.0);
    float height = 0.0;
    mat2 waveRotation = mat2(rotation.x, rotation.y, -rotation.y, rotation.x);
    for (int i = 0; i < 6; ++i)
    {
        vec2 direction = waveRotation * directions[i];
        float wavelength = wavelengths[i] * waves.w;
        float frequency = 6.28318530718 / wavelength;
        float amplitude = 0.5 * waves.z
            * (slopes[i] * wavelengths[i] / 2.468) * horizonFade;
        float phase = dot(direction, position) * frequency
            - sqrt(9.81 * frequency) * waves.y + float(i) * 1.73;
        // Bend each crest across its travel direction to avoid parallel stripes.
        vec2 crossDirection = vec2(-direction.y, direction.x);
        float crossPhase = dot(crossDirection, position) * frequency * 0.57
            + waves.y * 0.23;
        vec2 phaseGradient = direction + crossDirection * (0.57 * cos(crossPhase));
        phase += sin(crossPhase);
        float filterWeight = 1.0 - smoothstep(0.15, 0.65,
                                              footprint / wavelength);
        height += sin(phase) * amplitude * filterWeight;
        gradient += phaseGradient * cos(phase) * amplitude * frequency * filterWeight;
    }
    return vec3(height, gradient);
}
