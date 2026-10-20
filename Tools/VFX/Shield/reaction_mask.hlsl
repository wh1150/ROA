float t=saturate(Age/max(Duration,0.01));
float3 tile=float3(TileXY,TileZSeed.x);
float seed=TileZSeed.y;
float d=length(normalize(tile)-normalize(Hit));
if(Mode<0.5) {
    float reach=Patch*lerp(0.38,1.0,saturate(t*3));
    float cap=1-smoothstep(reach*0.65,reach,d);
    float ring=exp(-abs(d-reach*0.70)*22)*0.30;
    return saturate((cap+ring)*(1-smoothstep(0.18,1,t))*smoothstep(0,0.045,t));
}
if(Mode<1.5) {
    float selected=1-step(Patch,d);
    float fade=1-smoothstep(0.32+seed*0.12,0.92,t);
    return selected*fade*smoothstep(0,0.025,t);
}
float arrival=saturate((tile.z+1)*0.5)*0.45+seed*0.08;
float appear=smoothstep(arrival,arrival+0.10,t);
return appear*(1-smoothstep(0.70,1,t));
