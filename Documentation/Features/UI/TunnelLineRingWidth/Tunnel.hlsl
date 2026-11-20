// Ray from the eye inside a radius-1 tunnel; the near rim is z=0, the far cap is z=TunnelLength.
float aspect = abs(ddy(UV.y)) / max(abs(ddx(UV.x)), 1e-6);
// 2D view: ViewCenter (in the full frame's UV) lands at the widget center, magnified by ViewZoom.
float2 viewUV = float2(ViewCenterX, ViewCenterY) + (UV - 0.5) / max(ViewZoom, 0.01);
float2 p = (viewUV - 0.5) * 2.0;
p.x *= aspect;
p.y = -p.y;
p *= 1.0 + LensDistortion * dot(p, p);
float T = tan(radians(clamp(FOV, 1.0, 170.0)) * 0.5);
// The eye sits off the axis by (EyeHorizontal, EyeHeight) and keeps looking at the axis LookAhead ahead.
float2 eye = float2(EyeHorizontal, EyeHeight);
eye *= min(1.0, 0.95 / max(length(eye), 1e-6));
float3 f = normalize(float3(-eye, max(LookAhead, 0.01)));
float3 rt = normalize(cross(float3(0.0, 1.0, 0.0), f));
float3 up = cross(f, rt);
float3 d = rt * (p.x * T) + up * (p.y * T) + f;
float a = max(dot(d.xy, d.xy), 1e-6);
float b = 2.0 * dot(eye, d.xy);
float t = (-b + sqrt(max(b * b - 4.0 * a * (dot(eye, eye) - 1.0), 0.0))) / (2.0 * a);
float3 hit = float3(eye, CameraDepth) + d * t;

// Screen derivatives of arc length and depth on the surface. The arc form avoids the atan2 seam.
float3 hx = ddx(hit);
float3 hy = ddy(hit);
float aX = hit.x * hx.y - hit.y * hx.x;
float aY = hit.x * hy.y - hit.y * hy.x;
float aFw = max(length(float2(aX, aY)), 1e-6);
float zFw = max(length(float2(hx.z, hy.z)), 1e-6);
float z = hit.z;
float L = max(TunnelLength, 0.01);
float theta = atan2(hit.y, hit.x);
const float TAU = 6.28318531;

// Dots: an ellipse in surface space. Below one pixel, it is widened and dimmed by the lost area.
float N = round(max(DotsAround, 0.0));
float sA = TAU / max(N, 1.0);
float sZ = max(DotSpacing, 0.001);
float du = (frac(theta / sA + 0.5) - 0.5) * sA;
float dv = (frac(z / sZ) - 0.5) * sZ;
// Progress reveals in a circle spreading from the bottom center of the widget (0 = nothing, 1 = whole widget).
// Dots grow in as the front passes them.
float revealD = length(float2((UV.x - 0.5) * aspect, UV.y - 1.0)) / length(float2(0.5 * aspect, 1.0));
const float DotSoft = 0.12;
float dotGrow = saturate((saturate(DotProgress) * (1.0 + DotSoft) - revealD) / DotSoft);
float r = max(DotRadius * dotGrow, 1e-5);
float rA = max(r, aFw * 0.5);
float rZ = max(r, zFw * 0.5);
float2 e = float2(du / rA, dv / rZ);
float de = max(length(e), 1e-4);
float g = length(float2(e.x * aX / rA + e.y * hx.z / rZ, e.x * aY / rA + e.y * hy.z / rZ)) / de;
float dotMask = saturate((1.0 - de) / max(g, 1e-6) + 0.5) * (r / rA) * (r / rZ) * step(0.5, N);

// Lines along the depth and rings at equal 3D depth intervals. A count of 0 hides them.
float w = max(LineWidth, 0.0) * 0.5;
float LN = round(max(LineCount, 0.0));
float sL = TAU / max(LN, 1.0);
float ld = abs(frac((theta - radians(LineAngleOffset)) / sL + 0.5) - 0.5) * sL;
float wA = max(w, aFw * 0.5);
float lineMask = saturate((wA - ld) / aFw + 0.5) * (w / max(wA, 1e-6)) * step(0.5, LN);
float RN = round(max(RingCount, 0.0));
float rs = max(RingSpacing, 0.001);
float ringIndex = clamp(round(z / rs), 1.0, max(RN, 1.0));
float ringW = max(RingWidth < 0.0 ? LineWidth : RingWidth, 0.0) * 0.5;
float wZ = max(ringW, zFw * 0.5);
float ringMask = saturate((wZ - abs(z - ringIndex * rs)) / zFw + 0.5) * (ringW / max(wZ, 1e-6)) * step(0.5, RN);

// Composite in premultiplied alpha: surface, lines, dots, then the rim, cap and background regions.
float fade = exp(-max(FarFade, 0.0) * saturate(z / L));
float3 col = SurfaceColor.rgb * SurfaceColor.a;
float alpha = SurfaceColor.a;
const float LineSoft = 0.06;
float lineReveal = saturate((saturate(LineProgress) * (1.0 + LineSoft) - revealD) / LineSoft);
float m = max(lineMask, ringMask) * lineReveal * LineColor.a * fade;
col = col * (1.0 - m) + LineColor.rgb * m;
alpha = alpha * (1.0 - m) + m;
m = dotMask * DotColor.a * fade * saturate(DotOpacity);
col = col * (1.0 - m) + DotColor.rgb * m;
alpha = alpha * (1.0 - m) + m;
float surfaceMask = saturate(z / zFw + 0.5) * saturate((L - z) / zFw + 0.5);
float capMask = saturate((z - L) / zFw + 0.5);
float backgroundMask = saturate(1.0 - surfaceMask - capMask);
col = col * surfaceMask + CapColor.rgb * CapColor.a * capMask + BackgroundColor.rgb * BackgroundColor.a * backgroundMask;
alpha = alpha * surfaceMask + CapColor.a * capMask + BackgroundColor.a * backgroundMask;

return float4(col / max(alpha, 1e-5), alpha);
