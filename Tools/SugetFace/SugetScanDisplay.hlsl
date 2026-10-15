// Shared digital readout. Digits are decorative; the lower bar uses scan progress.
struct Readout
{
    float box(float2 p, float2 c, float2 h)
    {
        float d = max(abs(p.x - c.x) - h.x, abs(p.y - c.y) - h.y);
        return 1.0 - smoothstep(-0.0015, 0.0015, d);
    }
    float digit(float2 p, int value)
    {
        const int segments[10] = {63, 6, 91, 79, 102, 109, 125, 7, 127, 111};
        int bits = segments[clamp(value, 0, 9)];
        float v = 0.0;
        if (bits & 1) v += box(p, float2(.5,.08), float2(.31,.045));
        if (bits & 2) v += box(p, float2(.86,.27), float2(.045,.18));
        if (bits & 4) v += box(p, float2(.86,.73), float2(.045,.18));
        if (bits & 8) v += box(p, float2(.5,.92), float2(.31,.045));
        if (bits & 16) v += box(p, float2(.14,.73), float2(.045,.18));
        if (bits & 32) v += box(p, float2(.14,.27), float2(.045,.18));
        if (bits & 64) v += box(p, float2(.5,.5), float2(.31,.045));
        return saturate(v);
    }
    float row(float2 uv, float2 origin, float2 size, float tick, float seed, int count)
    {
        float2 p = (uv - origin) / size;
        int cell = (int)floor(p.x);
        if (cell < 0 || cell >= count || p.y < 0 || p.y > 1) return 0;
        int n = (int)floor(frac(sin(cell * 12.9898 + tick * 4.17 + seed) * 43758.5453) * 10);
        return digit(float2(frac(p.x) * 1.12, p.y), n);
    }
};
Readout r;
float2 uv = UV;
float t = max(Elapsed, 0.0);
float tick = floor(t * 12.0);
float progress = saturate(Progress);
float mask = 0;
float secondary = 0;
float2 center = float2(.5,.5);
float2 bounds = Mode < .5 ? float2(.43,.32) : float2(.44,.34);
// Full-face analysis covers the entire visor UV; its frame sits outside the mesh.
if (Mode >= .5 && Mode < 1.5) bounds = float2(.55,.55);
float outer = r.box(uv, center, bounds);
float inner = r.box(uv, center, bounds - .004);
mask += max(outer - inner, 0) * .55;
if (Mode < .5)
{
    // Keep the existing eyes unobscured in the center of the visor.
    mask += r.row(uv, float2(.14,.23), float2(.034,.075), tick, 3.0, 7);
    mask += r.row(uv, float2(.66,.23), float2(.034,.075), tick, 7.0, 5);
    [unroll] for (int i=0; i<10; ++i)
    {
        float h = .01 + .035 * frac(sin(i * 7.1 + tick) * 431.7);
        mask += r.box(uv, float2(.13 + i*.027,.76-h), float2(.008,h));
    }
    mask += r.row(uv, float2(.65,.68), float2(.035,.08), tick, 11.0, 5);
    // Short sweep along the edge; it never crosses the eyes.
    mask += r.box(uv, float2(.90,.36 + frac(t*.75)*.25), float2(.003,.035));
}
else
{
    mask += r.row(uv, float2(.12,.23), float2(.053,.11), tick, 17.0, 8);
    mask += r.row(uv, float2(.62,.41), float2(.044,.075), tick, 31.0, 5);
    mask += r.row(uv, float2(.62,.54), float2(.044,.075), tick, 47.0, 5);
    float2 q = (uv - float2(.32,.52)) * float2(1.0, 1.4);
    float radius = length(q);
    float ring = 1.0 - smoothstep(.002,.006,abs(radius - .14));
    float innerRing = 1.0 - smoothstep(.001,.004,abs(radius - .09));
    float angle = atan2(q.y,q.x);
    float sweep = pow(saturate(cos(angle - t*4.0)), 28.0) * step(radius,.14);
    mask += ring * .7 + innerRing*.3 + sweep*.7;
    mask += r.box(uv,float2(.32,.52),float2(.15,.0015))*.4;
    mask += r.box(uv,float2(.32,.52),float2(.0015,.11))*.4;
    [unroll] for (int i=0; i<16; ++i)
    {
        float h = .006 + .035 * frac(sin(i * 3.7 + tick) * 937.1);
        mask += r.box(uv,float2(.63+i*.014,.69-h),float2(.004,h));
    }
    secondary = Mode >= 1.5 ? outer * .055 : 0.0;
    float sweepLine = 1.0 - smoothstep(.001,.004,abs(uv.y - (.2 + frac(t*.65)*.6)));
    mask += sweepLine * outer * .22;
}
// Segmented progress rail shared by all three versions.
float rail = r.box(uv,float2(.5,.79),float2(.35,.009));
float fill = step(uv.x, .15 + progress*.70);
float gaps = step(.15,frac((uv.x-.15)*40.0));
mask += rail * gaps * (.15 + .85*fill);
float flicker = .94 + .06*sin(t*37.0);
float a = saturate(Active);
float3 color = Tint.rgb * (saturate(mask) * flicker + secondary) * a;
return float4(color, saturate(mask*.8 + secondary*3.0) * a);
