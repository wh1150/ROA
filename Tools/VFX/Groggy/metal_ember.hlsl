// Small incandescent metal fragment: hot head, short dim tail, rapid cooling.
float x=abs(UV.x-0.5);
float head=exp(-pow(x/0.19,2.0)-pow((UV.y-0.60)/0.23,2.0));
float tail=exp(-pow(x/0.095,2.0))*smoothstep(0.03,0.32,UV.y)*(1.0-smoothstep(0.42,0.73,UV.y))*0.22;
float3 hot=float3(5.0,3.5,1.8);
float3 amber=float3(2.0,0.58,0.10);
float3 dull=float3(0.28,0.035,0.003);
float3 temperature=lerp(hot,amber,smoothstep(0.0,0.22,Age));
temperature=lerp(temperature,dull,smoothstep(0.22,0.85,Age));
float fade=1.0-smoothstep(0.55,1.0,Age);
return (head+tail)*temperature*fade*1.2;
