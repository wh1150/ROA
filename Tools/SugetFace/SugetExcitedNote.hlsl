// Texture-free eighth note / paired eighth notes with a softly animated tilt.
float2 p = UV - .5;
float s = sin(Tilt), c = cos(Tilt);
p = float2(c*p.x - s*p.y, s*p.x + c*p.y) + .5;
float aa = max(length(fwidth(p)), .001);
float mask = 0;
if (Variant < .5)
{
    float2 head = (p - float2(.38,.76)) / float2(.155,.095);
    head.x += head.y * .28;
    mask = 1.0 - smoothstep(1.0-aa*8.0, 1.0+aa*8.0, length(head));
    float2 stem = abs(p-float2(.505,.475))-float2(.025,.28);
    mask = max(mask,1.0-smoothstep(-aa,aa,max(stem.x,stem.y)));
    // An eighth-note flag curls down from the upper stem.
    float flagCenter = .505 + .16*sin(saturate((p.y-.20)/.22)*2.0);
    float flag = (1.0-smoothstep(.018-aa,.018+aa,abs(p.x-flagCenter))) *
        smoothstep(.19,.205,p.y) * (1.0-smoothstep(.39,.42,p.y));
    mask = max(mask,flag);
}
else
{
    [unroll] for (int i=0;i<2;++i)
    {
        float x = .26 + i*.40;
        float y = .77 - i*.07;
        float2 head = (p-float2(x,y))/float2(.12,.08);
        head.x += head.y*.28;
        mask = max(mask,1.0-smoothstep(1.0-aa*9.0,1.0+aa*9.0,length(head)));
        float2 stem = abs(p-float2(x+.10,y-.25))-float2(.022,.25);
        mask = max(mask,1.0-smoothstep(-aa,aa,max(stem.x,stem.y)));
    }
    float beamY = .27 - (p.x-.36)*.175;
    float beam = (1.0-smoothstep(.032-aa,.032+aa,abs(p.y-beamY))) *
        smoothstep(.335,.36,p.x) * (1.0-smoothstep(.76,.785,p.x));
    mask = max(mask,beam);
}
return float4(Color.rgb, saturate(mask) * saturate(Opacity));
