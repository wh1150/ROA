// Eye-local coordinates keep UV placement separate from shape controls.
float aspect = max(Aspect, 0.0001);
float2 p = (UV - Center) * float2(aspect, 1.0);
float angle = radians(Rotation);
float s = sin(angle);
float c = cos(angle);
p = float2(c * p.x + s * p.y, -s * p.x + c * p.y);
float2 size = max(HalfSize, float2(0.0001, 0.0001)) * float2(aspect, 1.0);
float2 local = p / size;


float2 ContourUV = local * float2(0.2, 0.32) + 0.5;
// Eight cubic segments are sampled into a closed boundary; distance is approximate.
float4 points[8] = {Point0, Point1, Point2, Point3, Point4, Point5, Point6, Point7};
float2 handles[8] = {Handle0.xy, Handle1.xy, Handle2.xy, Handle3.xy,
    Handle4.xy, Handle5.xy, Handle6.xy, Handle7.xy};
float distanceSquared = 1e10;
bool inside = false;
[loop]
for (int i = 0; i < 8; ++i)
{
    int next = (i + 1) % 8;
    float2 a = points[i].xy;
    float2 b = a + handles[i];
    float2 d = points[next].xy;
    float2 c = d + points[next].zw;
    float2 previous = a;
    [loop]
    for (int step = 1; step <= 16; ++step)
    {
        float t = step / 16.0;
        float u = 1.0 - t;
        float2 current = u*u*u*a + 3.0*u*u*t*b + 3.0*u*t*t*c + t*t*t*d;
        float2 edge = current - previous;
        float2 relative = ContourUV - previous;
        float along = saturate(dot(relative, edge) / max(dot(edge, edge), 1e-12));
        float2 delta = relative - edge * along;
        distanceSquared = min(distanceSquared, dot(delta, delta));
        // Parity supplies the sign. Collapsed/horizontal edges never divide by zero.
        if ((previous.y > ContourUV.y) != (current.y > ContourUV.y))
        {
            float crossing = previous.x + (ContourUV.y - previous.y) * edge.x / edge.y;
            if (ContourUV.x < crossing) inside = !inside;
        }
        previous = current;
    }
}
float distance = sqrt(max(distanceSquared, 0.0)) * (inside ? -1.0 : 1.0);
float aa = max(fwidth(distance), 0.00001);
float mask = 1.0 - smoothstep(-aa, aa, distance);
return Color.rgb * max(Emission, 0.0) * mask;
