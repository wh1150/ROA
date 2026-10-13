// Retainer captures premultiplied color: sample and filter color and alpha together.
struct FHUDSurface
{
    float4 Composite(Texture2D Tex, SamplerState Samp, float2 UV, float2 Pixel,
        float Radius, float Opacity, float2 Offset, float Chromatic, float SharpOpacity)
    {
        float2 Split = float2(max(Chromatic, 0.0), 0.0) * Pixel;
        float4 Center = Texture2DSample(Tex, Samp, saturate(UV));
        float4 Red = Texture2DSample(Tex, Samp, saturate(UV + Split));
        float4 Blue = Texture2DSample(Tex, Samp, saturate(UV - Split));
        float4 Sharp = float4(Red.r, Center.g, Blue.b, max(Center.a, max(Red.a, Blue.a)));
        Sharp *= saturate(SharpOpacity);
        float4 Blur = 0;
        if (Opacity > 0.0)
        {
            float2 BehindUV = UV - Offset * Pixel;
            for (int Y = -1; Y <= 1; ++Y)
            {
                for (int X = -1; X <= 1; ++X)
                {
                    float Weight = (X == 0 ? 2.0 : 1.0) * (Y == 0 ? 2.0 : 1.0) / 16.0;
                    float2 SampleUV = BehindUV + float2(X, Y) * max(Radius, 0.0) * Pixel;
                    float Inside = all(SampleUV >= 0.0) && all(SampleUV <= 1.0);
                    Blur += Texture2DSample(Tex, Samp, saturate(SampleUV)) * Weight * Inside;
                }
            }
        }
        Blur *= saturate(Opacity);
        return Sharp + Blur * (1.0 - Sharp.a);
    }

    float Edge(float4 Color)
    {
        return dot(Color.rgb, float3(0.299, 0.587, 0.114)) + Color.a;
    }
};

FHUDSurface HUD;
uint Width, Height;
Texture.GetDimensions(Width, Height);
float2 Pixel = 1.0 / max(float2(Width, Height), 1.0);
float2 Offset = float2(BlurOffsetX, BlurOffsetY);
float4 Center = HUD.Composite(Texture, TextureSampler, UV, Pixel,
    BlurRadius, BlurOpacity, Offset, ChromaticPixels, SharpOpacity);
if (AntiAliasingStrength <= 0.0) return Center;

// FXAA direction uses both luminance and coverage, including dark transparent UI edges.
float NW = HUD.Edge(HUD.Composite(Texture, TextureSampler, UV + float2(-1, -1) * Pixel,
    Pixel, BlurRadius, BlurOpacity, Offset, ChromaticPixels, SharpOpacity));
float NE = HUD.Edge(HUD.Composite(Texture, TextureSampler, UV + float2(1, -1) * Pixel,
    Pixel, BlurRadius, BlurOpacity, Offset, ChromaticPixels, SharpOpacity));
float SW = HUD.Edge(HUD.Composite(Texture, TextureSampler, UV + float2(-1, 1) * Pixel,
    Pixel, BlurRadius, BlurOpacity, Offset, ChromaticPixels, SharpOpacity));
float SE = HUD.Edge(HUD.Composite(Texture, TextureSampler, UV + float2(1, 1) * Pixel,
    Pixel, BlurRadius, BlurOpacity, Offset, ChromaticPixels, SharpOpacity));
float M = HUD.Edge(Center);
float MinEdge = min(M, min(min(NW, NE), min(SW, SE)));
float MaxEdge = max(M, max(max(NW, NE), max(SW, SE)));
if (MaxEdge - MinEdge < max(0.0312, MaxEdge * 0.125)) return Center;

float2 Direction = float2(-((NW + NE) - (SW + SE)), (NW + SW) - (NE + SE));
float Reduce = max((NW + NE + SW + SE) * (0.25 / 8.0), 1.0 / 128.0);
Direction *= rcp(min(abs(Direction.x), abs(Direction.y)) + Reduce);
Direction = clamp(Direction, -8.0, 8.0) * Pixel;
float4 A = 0.5 * (
    HUD.Composite(Texture, TextureSampler, UV - Direction / 6.0, Pixel,
        BlurRadius, BlurOpacity, Offset, ChromaticPixels, SharpOpacity) +
    HUD.Composite(Texture, TextureSampler, UV + Direction / 6.0, Pixel,
        BlurRadius, BlurOpacity, Offset, ChromaticPixels, SharpOpacity));
float4 B = A * 0.5 + 0.25 * (
    HUD.Composite(Texture, TextureSampler, UV - Direction * 0.5, Pixel,
        BlurRadius, BlurOpacity, Offset, ChromaticPixels, SharpOpacity) +
    HUD.Composite(Texture, TextureSampler, UV + Direction * 0.5, Pixel,
        BlurRadius, BlurOpacity, Offset, ChromaticPixels, SharpOpacity));
float EdgeB = HUD.Edge(B);
float4 Filtered = EdgeB < MinEdge || EdgeB > MaxEdge ? A : B;
return lerp(Center, Filtered, saturate(AntiAliasingStrength));
