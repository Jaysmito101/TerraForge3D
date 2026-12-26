#ifndef TF3D_COLOR_GLSL
#define TF3D_COLOR_GLSL

vec3 tf3d_linear_to_display(vec3 linearColor)
{
    linearColor = max(linearColor, vec3(0.0));
    vec3 low    = linearColor * 12.92;
    vec3 high   = 1.055 * pow(linearColor, vec3(1.0 / 2.4)) - 0.055;
    return mix(high, low, lessThanEqual(linearColor, vec3(0.0031308)));
}

vec3 tf3d_display_to_linear(vec3 displayColor)
{
    displayColor = max(displayColor, vec3(0.0));
    vec3 low     = displayColor / 12.92;
    vec3 high    = pow((displayColor + 0.055) / 1.055, vec3(2.4));
    return mix(high, low, lessThanEqual(displayColor, vec3(0.04045)));
}

float tf3d_luminance(vec3 color)
{
    return dot(color, vec3(0.2126, 0.7152, 0.0722));
}

vec3 tf3d_rgb_to_hsv(vec3 color)
{
    vec4 p       = color.g < color.b ? vec4(color.bg, -1.0, 2.0 / 3.0) : vec4(color.gb, 0.0, -1.0 / 3.0);
    vec4 q       = color.r < p.x ? vec4(p.xyw, color.r) : vec4(color.r, p.yzx);
    float chroma = q.x - min(q.w, q.y);
    return vec3(abs(q.z + (q.w - q.y) / (6.0 * chroma + 1e-10)), chroma / (q.x + 1e-10), q.x);
}

vec3 tf3d_hsv_to_rgb(vec3 hsv)
{
    vec3 hue = clamp(abs(fract(hsv.x + vec3(1.0, 2.0 / 3.0, 1.0 / 3.0)) * 6.0 - 3.0) - 1.0, 0.0, 1.0);
    return hsv.z * mix(vec3(1.0), hue, hsv.y);
}

vec3 tf3d_expose(vec3 linearColor, float stops)
{
    return linearColor * exp2(stops);
}

vec3 tf3d_limit_luminance(vec3 linearColor, float maximum)
{
    linearColor = max(linearColor, vec3(0.0));
    return linearColor * min(1.0, maximum / max(tf3d_luminance(linearColor), 0.00001));
}

vec3 tf3d_contrast(vec3 displayColor, float contrast)
{
    vec3 low  = pow(displayColor, vec3(contrast));
    vec3 high = pow(1.0 - displayColor, vec3(contrast));
    return low / max(low + high, vec3(1e-6));
}

vec3 tf3d_levels(vec3 displayColor, float black, float white, float gamma)
{
    displayColor = clamp((displayColor - black) / max(white - black, 0.0001), 0.0, 1.0);
    return pow(displayColor, vec3(1.0 / max(gamma, 0.0001)));
}

vec3 tf3d_shadows_highlights(vec3 displayColor, float shadows, float highlights)
{
    float luminance = clamp(tf3d_luminance(displayColor), 0.0, 1.0);
    float dark      = (1.0 - luminance) * (1.0 - luminance);
    float bright    = luminance * luminance;
    return clamp(displayColor * exp2(shadows * dark + highlights * bright), 0.0, 1.0);
}

vec3 tf3d_agx_contrast(vec3 x)
{
    vec3 x2 = x * x;
    vec3 x4 = x2 * x2;
    return 15.5 * x4 * x2 - 40.14 * x4 * x + 31.96 * x4 - 6.868 * x2 * x + 0.4298 * x2 + 0.1191 * x - 0.00232;
}

// https://iolite-engine.com/blog_posts/minimal_agx_implementation
vec3 tf3d_tonemap_agx(vec3 linearColor)
{
    const mat3 inset = mat3(
        0.842479062253094, 0.0423282422610123, 0.0423756549057051,
        0.0784335999999992, 0.878468636469772, 0.0784336,
        0.0792237451477643, 0.0791661274605434, 0.879142973793104);
    const mat3 outset = mat3(
        1.19687900512017, -0.0528968517574562, -0.0529716355144438,
        -0.0980208811401368, 1.15190312990417, -0.0980434501171241,
        -0.0990297440797205, -0.0989611768448433, 1.15107367264116);
    const float minimumEv = -12.47393;
    const float maximumEv = 4.026069;

    linearColor = max(inset * linearColor, vec3(1e-10));
    linearColor = (clamp(log2(linearColor), minimumEv, maximumEv) - minimumEv) / (maximumEv - minimumEv);
    return clamp(outset * tf3d_agx_contrast(linearColor), 0.0, 1.0);
}

// Narkowicz 2015, "ACES Filmic Tone Mapping Curve", display encoded like AgX.
vec3 tf3d_tonemap_aces(vec3 linearColor)
{
    linearColor = clamp((linearColor * (2.51 * linearColor + 0.03)) / (linearColor * (2.43 * linearColor + 0.59) + 0.14), 0.0, 1.0);
    return tf3d_linear_to_display(linearColor);
}

vec3 tf3d_saturate_color(vec3 color, float saturation)
{
    return mix(vec3(tf3d_luminance(color)), color, saturation);
}

vec3 tf3d_vibrance(vec3 color, float vibrance)
{
    float highest      = max(color.r, max(color.g, color.b));
    float lowest       = min(color.r, min(color.g, color.b));
    float colorfulness = (highest - lowest) / max(highest, 0.00001);
    return tf3d_saturate_color(color, 1.0 + vibrance * (1.0 - colorfulness));
}

vec3 tf3d_shift_hue(vec3 color, float angle)
{
    const vec3 GRAY_AXIS = vec3(0.57735027);
    return color * cos(angle) + cross(GRAY_AXIS, color) * sin(angle) +
           GRAY_AXIS * dot(GRAY_AXIS, color) * (1.0 - cos(angle));
}

vec3 tf3d_white_point_lms(float temperature, float tint)
{
    float x  = 0.31271 - temperature * (temperature < 0.0 ? 0.1 : 0.05);
    float y  = 2.87 * x - 3.0 * x * x - 0.27509507 + tint * 0.05;
    vec3 xyz = vec3(x, y, 1.0 - x - y) / y;
    return vec3(
        dot(xyz, vec3(0.7328, 0.4296, -0.1624)),
        dot(xyz, vec3(-0.7036, 1.6975, 0.0061)),
        dot(xyz, vec3(0.0030, 0.0136, 0.9834)));
}

vec3 tf3d_white_balance(vec3 linearColor, float temperature, float tint)
{
    const mat3 toLms = mat3(
        0.390405, 0.0708416, 0.0231082,
        0.549941, 0.963172, 0.128021,
        0.00892632, 0.00135775, 0.936245);
    vec3 balance = tf3d_white_point_lms(0.0, 0.0) / tf3d_white_point_lms(temperature, tint);
    return max(inverse(toLms) * (toLms * linearColor * balance), vec3(0.0));
}

vec3 tf3d_lift_gamma_gain(vec3 displayColor, vec3 lift, vec3 gamma, vec3 gain)
{
    displayColor = max(displayColor * gain + lift * (1.0 - displayColor), vec3(0.0));
    return pow(displayColor, 1.0 / max(gamma, vec3(0.0001)));
}

vec3 tf3d_split_tone(vec3 displayColor, vec3 shadowTint, vec3 highlightTint, float balance)
{
    float luminance = tf3d_luminance(displayColor);
    vec3 tint       = mix(shadowTint, highlightTint, smoothstep(0.0, 1.0, luminance + balance));
    return displayColor * tint / max(tf3d_luminance(tint), 0.0001);
}

#endif
