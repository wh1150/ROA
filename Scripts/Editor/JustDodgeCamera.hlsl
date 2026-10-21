// Viewport UVs keep the effect centered in windowed PIE and at different screen percentages.
// Runtime evaluates the editable CurveFloat. Do not apply another envelope here.
float amount = saturate(EffectStrength);
if (amount <= 0.00001)
{
    return SceneColor.rgb;
}

float2 offset = UV - FocusCenter.xy;
float radius = length(offset * float2(1.0, 0.85));
float edge = smoothstep(InnerRadius, max(OuterRadius, InnerRadius + 0.01), radius);
float2 streak = offset * BlurRadius * edge * amount;
float3 blurred = SceneColor.rgb * 2.0;
float totalWeight = 2.0;
[unroll]
for (int tap = 0; tap < 12; ++tap)
{
    float position = (float(tap) / 11.0 - 0.5) * 2.0;
    float weight = 1.0 - abs(position) * 0.65;
    float2 sampleViewportUV = saturate(UV + streak * position);
    float2 sampleUV = ClampSceneTextureUV(ViewportUVToSceneTextureUV(sampleViewportUV, 14), 14);
    blurred += SceneTextureLookup(sampleUV, 14, true).rgb * weight;
    totalWeight += weight;
}
blurred /= totalWeight;

float luminance = dot(blurred, float3(0.2126, 0.7152, 0.0722));
float3 graded = lerp(blurred, luminance.xxx, saturate(Desaturation) * amount);
graded *= lerp(float3(1.0, 1.0, 1.0), CoolTint.rgb, amount);
graded *= 1.0 - saturate(Darken) * amount;
graded *= 1.0 - saturate(VignetteStrength) * edge * amount;
return graded;
