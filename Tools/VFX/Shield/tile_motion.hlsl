float3 tile=float3(TileXY,TileZSeed.x);
float seed=TileZSeed.y;
float3 outward=normalize(tile);
if(Mode>0.5 && Mode<1.5) {
    float selected=1-step(Patch,length(outward-normalize(Hit)));
    float seconds=max(0,Age-0.065-seed*0.035);
    float3 pivot=Center+tile*Radius;
    float3 p=WorldPos-pivot;
    float3 axis=normalize(float3(sin(seed*41+1),cos(seed*63+2),sin(seed*29+3)));
    float angle=seconds*(2.5+seed*4.5);
    float3 rotated=p*cos(angle)+cross(axis,p)*sin(angle)+axis*dot(axis,p)*(1-cos(angle));
    float3 travel=outward*(65+seed*80)*seconds+float3(0,0,-260)*seconds*seconds;
    return selected*(rotated-p+travel);
}
// Impact displacement uses the original material's normal/cosine hit branch.
return float3(0,0,0);
