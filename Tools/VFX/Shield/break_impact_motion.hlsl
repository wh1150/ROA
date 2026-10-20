float3 tile=float3(TileXY,TileZSeed.x);
float seed=TileZSeed.y;
float3 outward=normalize(tile);
if(Mode>0.5 && Mode<1.5) {
    float distance=length(outward-normalize(Hit));
    float selected=1-step(Patch,distance);
    float proximity=pow(saturate(1-distance/max(Patch,0.01)),1.5);
    float seconds=max(0,Age-0.025-(1-proximity)*0.06-seed*0.02);
    float3 pivot=Center+tile*Radius;
    float3 p=WorldPos-pivot;
    float3 axis=normalize(float3(sin(seed*41+1),cos(seed*63+2),sin(seed*29+3)));
    float angle=seconds*Break_SpinSpeed*(0.5+seed*0.75);
    float3 rotated=p*cos(angle)+cross(axis,p)*sin(angle)+axis*dot(axis,p)*(1-cos(angle));
    float3 spread=outward-normalize(Hit)*dot(outward,normalize(Hit));
    spread/=max(length(spread),0.001);
    float3 velocity=outward*Break_OutwardSpeed*(0.65+seed*0.7)*(0.6+proximity*0.4)
        +spread*Break_SpreadSpeed*(0.3+proximity*0.7)
        +float3(0,0,Break_UpwardSpeed)*(0.25+proximity*0.75)*(0.85+seed*0.3);
    float3 travel=velocity*seconds+float3(0,0,-0.5*Break_Gravity)*seconds*seconds;
    return selected*(rotated-p+travel);
}
return float3(0,0,0);
