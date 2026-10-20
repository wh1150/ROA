// Thin white-hot discharge channel with connected, tapered side leaders.
// Stable per-particle topology; only luminance flickers during its short life.
float2 pts[25];
float seed = Seed * 173.31 + 5.73;
for (int j=0; j<=24; ++j) {
    float t=(float)j/24.0;
    float q=t*5.0;
    float k=floor(q), f=frac(q);
    f=f*f*(3.0-2.0*f);
    float r0=frac(sin((k+seed)*12.9898)*43758.5453);
    float r1=frac(sin((k+1.0+seed)*12.9898)*43758.5453);
    float fine=frac(sin((j+seed*1.73)*39.346)*47453.5453);
    float envelope=sin(t*3.14159265);
    float y=0.5+((lerp(r0,r1,f)-0.5)*0.48+(fine-0.5)*0.12)*envelope;
    pts[j]=float2(0.045+t*0.91,y);
}
float core=0.0, halo=0.0;
float aa=max(length(fwidth(UV))*0.48,0.00045);
for (int j=0; j<24; ++j) {
    float2 a=pts[j], v=pts[j+1]-a;
    float t=saturate(dot(UV-a,v)/max(dot(v,v),0.000001));
    float d=length(UV-a-v*t);
    float along=((float)j+t)/24.0;
    float width=lerp(0.0021,0.00065,pow(along,1.3));
    float coverage=1.0-smoothstep(max(0.0,width-aa),width+aa,d);
    core=max(core,coverage*lerp(1.0,0.45,along));
    halo=max(halo,exp(-d*230.0)*0.28);
}
for (int b=0; b<2; ++b) {
    float br=frac(sin((b+seed)*57.17)*43758.5453);
    if (br < 0.55) continue;
    int anchor=5+b*5+(int)(br*3.0);
    float2 origin=pts[anchor];
    float signY=(b==1)?-1.0:1.0;
    signY*=frac(seed*0.43)>0.5?1.0:-1.0;
    float2 a=origin;
    float extent=0.13+br*0.15;
    for (int j=1; j<=9; ++j) {
        float t=(float)j/9.0;
        float r=frac(sin((j+b*17+seed)*27.13)*41753.5453)-0.5;
        float2 z=origin+float2(t*extent,signY*(t*(0.16+br*0.10)+r*0.065*sin(t*3.14159)));
        float2 v=z-a;
        float h=saturate(dot(UV-a,v)/max(dot(v,v),0.000001));
        float d=length(UV-a-v*h);
        float taper=1.0-((j-1.0+h)/9.0);
        float width=0.00125*taper+0.00025;
        float coverage=1.0-smoothstep(max(0.0,width-aa),width+aa,d);
        core=max(core,coverage*taper*0.60);
        halo=max(halo,exp(-d*310.0)*taper*0.10);
        a=z;
    }
}
float flash=(1.0-smoothstep(0.12,1.0,Age))*smoothstep(0.0,0.025,Age);
float flicker=0.70+0.30*pow(sin(Age*23.0+seed),2.0);
return (float3(6.5,7.6,9.0)*core+float3(0.06,0.14,0.28)*halo)*flash*flicker;
