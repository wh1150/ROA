// Procedural UI primitives. Distances and dimensions are in designer pixels.
struct FHUDShapes
{
    float Segment(float2 p, float2 a, float2 b)
    {
        float2 ab=b-a;
        return length(p-a-ab*saturate(dot(p-a,ab)/max(dot(ab,ab),0.0001)));
    }
    float Box(float2 p,float2 h)
    {
        float2 d=abs(p)-h;
        return length(max(d,0.0))+min(max(d.x,d.y),0.0);
    }
    float Triangle(float2 p,float2 a,float2 b,float2 c)
    {
        float d=min(Segment(p,a,b),min(Segment(p,b,c),Segment(p,c,a)));
        float ca=(b.x-a.x)*(p.y-a.y)-(b.y-a.y)*(p.x-a.x);
        float cb=(c.x-b.x)*(p.y-b.y)-(c.y-b.y)*(p.x-b.x);
        float cc=(a.x-c.x)*(p.y-c.y)-(a.y-c.y)*(p.x-c.x);
        bool inside=(ca>=0 && cb>=0 && cc>=0)||(ca<=0 && cb<=0 && cc<=0);
        return inside?-d:d;
    }
};
FHUDShapes S;
float2 size=max(LayerSize.xy,1.0);
float2 p=(UV-0.5)*size;
float2 n=p/max(size.x,size.y);
p*=1.0+Warp*dot(n,n);
float angle=radians(Rotation+Spin*RealTime);
float si=sin(angle),co=cos(angle);
float2 q=float2(co*p.x+si*p.y,-si*p.x+co*p.y);
float r=length(q);
float theta=frac(atan2(q.x,-q.y)/6.28318530718+1.0);
float turn=frac(theta-StartAngle/360.0+1.0);
float span=saturate(ArcSpan/360.0);
float arcDist=(turn<=span)?-min(turn,span-turn)*6.2831853*max(r,1.0):min(turn-span,1.0-turn)*6.2831853*max(r,1.0);
float d=100000.0,secondaryD=100000.0;
float3 mainRGB=Color.rgb;
float2 halfRect=max(RectSize.xy*0.5,0.001);
if(Shape<0.5)
{
    d=abs(r-Radius)-Stroke*0.5;
    if(Count>0.5)
    {
        float angular=abs(frac(theta*Count+0.5)-0.5);
        float gap=(angular-DashDuty*0.5)*6.2831853*max(r,1.0)/Count;
        d=max(d,gap);
    }
    if(ArcSpan<359.99) d=max(d,arcDist);
}
else if(Shape<1.5)
{
    float angular=abs(frac(theta*max(Count,1.0)+0.5)-0.5);
    float tickDist=angular*6.2831853*max(r,1.0)/max(Count,1.0)-DashWidth*0.5;
    d=max(abs(r-Radius)-Stroke*0.5,tickDist);
    if(ArcSpan<359.99) d=max(d,arcDist);
    float index=floor(theta*max(Count,1.0)+0.5);
    if(MajorEvery>0.5 && fmod(index,MajorEvery)<0.5) mainRGB=AccentColor.rgb;
}
else if(Shape<2.5)
{
    d=max(r-Radius,InnerRadius-r);
    if(InnerRadius<0.001) d=r-Radius;
    if(ArcSpan<359.99) d=max(d,arcDist);
}
else if(Shape<3.5)
{
    float box=S.Box(q,halfRect);
    d=Filled>0.5?box:abs(box)-Stroke*0.5;
    if(Diagonals>0.5) secondaryD=S.Segment(q,float2(-halfRect.x,halfRect.y),float2(halfRect.x,-halfRect.y))-Stroke*0.5;
    if(Diagonals>1.5)
    {
        float backslash=S.Segment(q,-halfRect,halfRect)-Stroke*0.5;
        secondaryD=Diagonals>2.5?min(secondaryD,backslash):backslash;
    }
}
else if(Shape<4.5)
{
    float triangleDist=S.Triangle(q,float2(0,-halfRect.y),float2(halfRect.x,halfRect.y),float2(-halfRect.x,halfRect.y));
    d=Filled>0.5?triangleDist:abs(triangleDist)-Stroke*0.5;
}
else if(Shape<5.5)
{
    d=r-Radius;
}
else if(Shape<6.5)
{
    d=S.Box(q,float2(halfRect.x,Stroke*0.5));
    if(Count>0.5)
    {
        float seg=RectSize.x/max(Count,1.0);
        d=max(d,abs(frac((q.x+halfRect.x)/seg+0.5)-0.5)*seg-seg*DashDuty*0.5);
    }
}
else if(Shape<7.5)
{
    float2 pitch=max(GridPitch.xy,1.0);
    float2 nearest=abs(q-round(q/pitch)*pitch);
    d=min(nearest.x,nearest.y)-Stroke*0.5;
    secondaryD=length(nearest)-DotRadius;
}
else if(Shape<8.5)
{
    float vignette=saturate(1.0-dot(n,n)*Vignette);
    mainRGB=lerp(Color.rgb,SecondaryColor.rgb,exp(-dot(n,n)*12.0))*vignette;
    d=-1.0;
}
else
{
    float2 pitch=max(GridPitch.xy,1.0);
    float2 cell=floor(q/pitch);
    float hash=frac(sin(dot(cell,float2(127.1,311.7))+Seed)*43758.5453);
    float hash2=frac(sin(dot(cell,float2(269.5,183.3))+Seed)*43758.5453);
    float2 local=frac(q/pitch)*pitch;
    float2 pos=float2(hash,hash2)*pitch;
    d=hash>Density?100000.0:S.Box(local-pos,float2(DotRadius,DotRadius));
}
float aa=max(fwidth(d),0.65)*max(Feather,0.01);
float mainMask=1.0-smoothstep(-aa,aa,d);
float secondaryAA=max(fwidth(secondaryD),0.65)*max(Feather,0.01);
float secondaryMask=1.0-smoothstep(-secondaryAA,secondaryAA,secondaryD);
float halo=GlowWidth>0.001?exp(-max(d,0.0)/GlowWidth)*GlowStrength*(1.0-mainMask):0.0;
float a=saturate((mainMask+halo)*Color.a);
float b=saturate(secondaryMask*SecondaryColor.a);
float total=a+b*(1.0-a);
float3 rgb=(mainRGB*a+SecondaryColor.rgb*b*(1.0-a))/max(total,0.00001);
return float4(rgb*Brightness,total*saturate(Opacity));
