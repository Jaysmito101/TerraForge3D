// Requires base_shape_helpers.glsl and noise_2d.glsl.

vec2 tf3d_shape_domain(vec2 uv, float scale, float degrees, vec2 offset)
{
    return tf3d_shape_rotate((uv * 2.0f - vec2(1.0f)) * scale, degrees) + clamp(offset, vec2(-10000.0f), vec2(10000.0f));
}

float tf3d_shape_seed(int seed, int channel)
{
    uint hash = tf3d_hash(uvec3(seed, u_NoiseSeed, channel));
    return float(hash % 65536u) / 128.0f;
}

float tf3d_shape_noise(vec2 domain, float seed)
{
    return tf3d_noise2(domain, u_NoiseAlgorithm, clamp(u_NoiseJitter, 0.0f, 1.0f), seed);
}

vec2 tf3d_shape_noise_vec2(vec2 domain, float seed)
{
    return vec2(tf3d_shape_noise(domain, seed), tf3d_shape_noise(domain + vec2(37.2f, -11.7f), seed + 71.3f));
}

vec2 tf3d_shape_user_warp(vec2 domain, float seed)
{
    float warp = clamp(abs(u_NoiseWarp), 0.0f, 4.0f);
    return warp > 0.0001f ? domain + tf3d_shape_noise_vec2(domain * 0.5f, seed) * warp * 0.5f : domain;
}

float tf3d_shape_edge_noise(vec2 uv)
{
    const mat2 m    = mat2(1.6f, 1.2f, -1.2f, 1.6f);
    float frequency = max(abs(u_NoiseFrequency), 0.0001f);
    uv *= clamp(frequency * 10.0f, 0.75f, 4.0f) / frequency;
    float value = 0.70f * tf3d_snoise2(uv);
    uv          = m * uv;
    value += 0.22f * tf3d_snoise2(uv);
    uv = m * uv;
    value += 0.05f * tf3d_snoise2(uv);
    return value;
}

float tf3d_shape_octave_weight(float density)
{
    return smoothstep(2.5f, 6.0f, float(u_Resolution) / max(density, 0.0001f));
}

float tf3d_shape_fbm(vec2 domain, float density, int octaves, float lacunarity, float gain, float seed)
{
    float spacing   = clamp(lacunarity, 1.0f, 4.0f);
    float decay     = clamp(gain, 0.0f, 0.95f);
    float value     = 0.0f;
    float amplitude = 1.0f;
    float total     = 0.0f;
    for (int i = 0; i < clamp(octaves, 1, 16); ++i) {
        float weight = tf3d_shape_octave_weight(density);
        if (weight > 0.0f) {
            value += tf3d_shape_noise(domain, seed + float(i) * 11.73f) * amplitude * weight;
        }
        total += amplitude;
        amplitude *= decay;
        domain = TF3D_OCTAVE_ROTATION * domain * spacing + vec2(17.13f, 9.71f);
        density *= spacing;
    }
    return value / total;
}

float tf3d_shape_eroded_fbm(vec2 domain, float density, int octaves, float lacunarity, float gain, float damping, float seed)
{
    const float DELTA = 0.02f;
    float spacing     = clamp(lacunarity, 1.0f, 4.0f);
    float decay       = clamp(gain, 0.0f, 0.95f);
    float value       = 0.0f;
    float amplitude   = 1.0f;
    float total       = 0.0f;
    vec2 slope        = vec2(0.0f);
    mat2 toOctave     = mat2(1.0f);
    for (int i = 0; i < clamp(octaves, 1, 16); ++i) {
        float weight = tf3d_shape_octave_weight(density);
        total += amplitude;
        if (weight > 0.0f) {
            float octaveSeed = seed + float(i) * 11.73f;
            float centre     = tf3d_shape_noise(domain, octaveSeed);
            vec2 gradient    = vec2(
                                tf3d_shape_noise(domain + vec2(DELTA, 0.0f), octaveSeed) - centre,
                                tf3d_shape_noise(domain + vec2(0.0f, DELTA), octaveSeed) - centre) /
                            DELTA;
            slope += gradient * toOctave * weight * 0.5f;
            value += centre * amplitude * weight / (1.0f + damping * dot(slope, slope));
        }
        amplitude *= decay;
        domain   = TF3D_OCTAVE_ROTATION * domain * spacing + vec2(17.13f, 9.71f);
        toOctave = TF3D_OCTAVE_ROTATION * toOctave;
        density *= spacing;
    }
    return value / total;
}

float tf3d_shape_ridged(vec2 domain, float density, int octaves, float lacunarity, float gain, float seed)
{
    const float CREST_RADIUS = 0.03f;
    float spacing            = clamp(lacunarity, 1.0f, 4.0f);
    float decay              = clamp(gain, 0.0f, 0.95f);
    float value              = 0.0f;
    float amplitude          = 1.0f;
    float total              = 0.0f;
    float parent             = 1.0f;
    for (int i = 0; i < clamp(octaves, 1, 24); ++i) {
        float weight = tf3d_shape_octave_weight(density);
        if (weight <= 0.0f && i > 0)
            break;
        float source = tf3d_shape_noise(domain, seed + float(i) * 11.73f);
        float ridge  = clamp(1.0f + CREST_RADIUS - sqrt(source * source + CREST_RADIUS * CREST_RADIUS), 0.0f, 1.0f);
        ridge *= ridge;
        value += ridge * amplitude * parent * weight;
        total += amplitude;
        parent = mix(1.0f, clamp(0.12f + 1.5f * ridge, 0.0f, 1.0f), weight) * mix(1.0f, parent, 0.5f);
        amplitude *= decay;
        domain = TF3D_OCTAVE_ROTATION * domain * spacing + vec2(17.13f, 9.71f);
        density *= spacing;
    }
    return value / max(total, TF3D_SHAPE_EPSILON);
}
