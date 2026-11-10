// Preserve the original multi-tone flow for normal hits; recolor only guard impacts.
float luminance=dot(Flow,float3(.2126,.7152,.0722));
float guardLuminance=max(dot(GuardImpactColor,float3(.2126,.7152,.0722)),.001);
float3 coloredFlow=lerp(Flow,luminance*GuardImpactColor/guardLuminance,saturate(IsGuardImpact));
float l=dot(coloredFlow,float3(.2126,.7152,.0722));
return max(0,lerp(l.xxx,coloredFlow,lerp(SurfaceWaveSaturation,ArmorWaveSaturation,Cell)))
    *lerp(SurfaceWaveBrightness,ArmorWaveBrightness,Cell)*lerp(1,ArmorFlowMix,Cell);
