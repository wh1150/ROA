// Eye-local coordinates keep UV placement separate from shape controls.
float aspect = max(Aspect, 0.0001);
float2 p = (UV - Center) * float2(aspect, 1.0);
float angle = radians(Rotation);
float s = sin(angle);
float c = cos(angle);
p = float2(c * p.x + s * p.y, -s * p.x + c * p.y);
float2 size = max(HalfSize, float2(0.0001, 0.0001)) * float2(aspect, 1.0);
float2 local = p / size;

// Narrow each end independently; the untapered half retains its round belly.
float top = smoothstep(0.0, 1.0, -local.y);
float bottom = smoothstep(0.0, 1.0, local.y);
float width = max(0.05, 1.0 - clamp(TopTaper, 0.0, 0.95) * top
    - clamp(BottomTaper, 0.0, 0.95) * bottom);
float2 warped = float2(p.x / width, p.y);
float r = clamp(Radius, 0.0, min(size.x, size.y));
float2 q = abs(warped) - size + r;
float boxDistance = length(max(q, 0.0)) + min(max(q.x, q.y), 0.0) - r;
float ovalDistance = (length(warped / size) - 1.0) * min(size.x, size.y);
float bodyDistance = lerp(boxDistance, ovalDistance, saturate(OvalBlend));

// A curved lens has a convex upper edge, concave lower edge and round thin ends.
float x = local.x;
float bend = clamp(CurveBend, -1.0, 1.0);
float centerY = bend * (x * x - 1.0);
float halfThickness = clamp(CurveThickness, 0.02, 1.0)
    * sqrt(saturate(1.0 - x * x));
float slope = 2.0 * bend * x * size.y / size.x;
float curveDistance = (abs(local.y - centerY) - halfThickness)
    * size.y / sqrt(1.0 + slope * slope);
curveDistance = max(curveDistance, (abs(x) - 1.0) * size.x);
float d = lerp(bodyDistance, curveDistance, saturate(CurveBlend));

// The lid clips sad eyes; droplets are formed by tapering, never by this cut.
float lidTilt = clamp(UpperLidTilt, -1.0, 1.0);
float lidCurve = clamp(UpperLidCurve, -1.0, 1.0);
float lidY = clamp(UpperLidHeight, -1.0, 1.0) + lidTilt * x
    + lidCurve * (1.0 - x * x);
float lidSlope = (lidTilt - 2.0 * lidCurve * x) * size.y / size.x;
float lidDistance = (lidY - local.y) * size.y / sqrt(1.0 + lidSlope * lidSlope);
d = max(d, lidDistance);

// The lower lid keeps the area above its curve, independently of the upper lid.
float lowerTilt = clamp(LowerLidTilt, -1.0, 1.0);
float lowerCurve = clamp(LowerLidCurve, -1.0, 1.0);
float lowerY = clamp(LowerLidHeight, -1.0, 1.0) + lowerTilt * x
    + lowerCurve * (1.0 - x * x);
float lowerSlope = (lowerTilt - 2.0 * lowerCurve * x) * size.y / size.x;
float lowerDistance = (local.y - lowerY) * size.y / sqrt(1.0 + lowerSlope * lowerSlope);
d = max(d, lowerDistance);

// Warp/ellipse/lens distances are approximations; pixel derivatives keep edges antialiased.
float aa = clamp(fwidth(d), 0.00001, 0.01);
return 1.0 - smoothstep(-aa, aa, d);
