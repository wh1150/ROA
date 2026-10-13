"""Create the local floor ribbon and decorative scan probes (no map changes)."""
import unreal

PATH = "/Game/Ter/Companion/Scan/M_ScanAmbient"
material = unreal.load_asset(PATH)
creating = material is None
if creating:
    material = unreal.AssetToolsHelpers.get_asset_tools().create_asset(
        "M_ScanAmbient", "/Game/Ter/Companion/Scan", unreal.Material, unreal.MaterialFactoryNew())
material.set_editor_property("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)
material.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
material.set_editor_property("two_sided", True)
material.set_editor_property("disable_depth_test", False)
material.set_editor_property("allow_translucent_custom_depth_writes", True)
# Faint telemetry must stop excluding the scan tint through custom depth;
# otherwise the un-tinted background keeps dimmed modules looking opaque.
material.set_editor_property("opacity_mask_clip_value", 0.1)
material.set_editor_property("translucency_pass", unreal.MaterialTranslucencyPass.MTP_BEFORE_DOF)

lib = unreal.MaterialEditingLibrary
mask = (lib.create_material_expression(material, unreal.MaterialExpressionCustom, 0, 0)
        if creating else next(node for node in lib.get_material_expressions(material)
                              if isinstance(node, unreal.MaterialExpressionCustom)))
mask.set_editor_property("description", "Layered scan ribbon / anchored probe ring, beam and telemetry panel")
mask.set_editor_property("output_type", unreal.CustomMaterialOutputType.CMOT_FLOAT1)
mask.set_editor_property("code", r"""
float t = max(AmbientElapsed, 0.0);
float2 aa = max(float2(fwidth(UV.x), fwidth(UV.y)) * 0.65, float2(0.0001, 0.001));
struct FScanGlyph
{
    float Box(float2 p, float2 size, float2 aa)
    {
        float2 v = 1.0 - smoothstep(size - aa, size + aa, abs(p));
        return v.x * v.y;
    }
    float Hash(float v) { return frac(sin(v * 12.9898 + 78.233) * 43758.5453); }
    float LightDot(float2 p, float2 size, float2 aa)
    {
        // A luminous center with a continuous radial falloff, not a filled glyph.
        float2 q = p / size;
        float radius = length(q);
        float edge = max(0.02, max(aa.x / size.x, aa.y / size.y));
        float core = exp(-3.5 * dot(q, q));
        float halo = 0.16 * exp(-1.5 * dot(q, q));
        return (core + halo) / 1.16 * (1.0 - smoothstep(0.85, 1.25 + edge, radius));
    }
    float SevenDotLayers(float2 cell, float2 aa, float row)
    {
        // Both cuffs share seven light layers; each successive layer is weaker.
        return LightDot(cell - 0.5, float2(0.26, 0.38), aa)
            * pow(0.72, clamp(row, 0.0, 6.0));
    }
    float DotPulse(float t, float row)
    {
        return lerp(0.50, 1.0, 0.5 + 0.5 * cos(t * 12.566371 - row * 0.18));
    }
    float DotLife(float t)
    {
        return 1.0 - smoothstep(1.20, 1.82, t);
    }
    float CuffReveal(float t, float h)
    {
        return smoothstep(0.0, 0.08, t)
            * (1.0 - smoothstep(saturate(t / 0.18) - 0.06, saturate(t / 0.18) + 0.06, h));
    }
    float Line(float2 p, float2 a, float2 b, float width, float2 aa)
    {
        float2 ab = b - a;
        float2 q = p - a - ab * saturate(dot(p - a, ab) / max(dot(ab, ab), 0.00001));
        float edge = max(aa.x, aa.y);
        // Center pixel coverage on the thinner stroke, not a full-bright AA fringe.
        width *= 0.55;
        return saturate((width + edge * 0.5 - length(q)) / max(edge, 0.000001));
    }
    float Outline(float2 p, float2 size, float width, float2 aa)
    {
        return saturate(Box(p, size, aa) - Box(p, size - width * 0.55, aa));
    }
    float Ring(float2 p, float radius, float width, float2 aa)
    {
        // Correct the display plane's width/height ratio so instrument rings stay circular.
        float d = length(p * float2(1.583333, 1.0));
        float edge = max(aa.x * 1.583333, aa.y);
        return saturate((width * 0.55 + edge * 0.5 - abs(d - radius)) / max(edge, 0.000001));
    }
    // Activity is confined to the hold, leaving the approved arrival/departure untouched.
    float Hold(float t)
    {
        return smoothstep(0.40, 0.52, t) * (1.0 - smoothstep(1.52, 1.68, t));
    }
    float Activity(float t, float id, float seed)
    {
        float key = id * 19.0 + seed * 37.0;
        float period = lerp(0.52, 0.86, frac(id * 0.41421356 + seed * 0.73205081));
        // Give every module a first refresh during this short hold, not an arbitrary
        // phase that may miss the entire lifetime of a scan.
        float first = lerp(0.56, 1.08, frac(id * 0.61803399 + seed * 0.38196601));
        float clock = max((t - first) / period, 0.0);
        float cycle = floor(clock);
        float local = frac(clock) * period;
        float width = lerp(0.13, 0.21, Hash(key + cycle * 11.0 + 3.0));
        float gap = local;
        float blink = smoothstep(0.0, 0.025, gap)
            * (1.0 - smoothstep(width - 0.045, width, gap));
        // Occasional short second pulse, with soft edges rather than hard on/off steps.
        float echoGap = gap - width - 0.045;
        float echo = smoothstep(0.0, 0.014, echoGap)
            * (1.0 - smoothstep(0.030, 0.060, echoGap))
            * step(0.64, Hash(key + cycle * 13.0 + 5.0));
        float low = lerp(0.008, 0.06, Hash(key + 6.0));
        float brightness = lerp(1.0, low, max(blink, echo));
        float breathe = 0.95 + 0.05 * cos(t * 13.0 + key);
        return lerp(1.0, brightness * breathe, Hold(t));
    }
    float Update(float t, float id, float seed)
    {
        float clock = t * lerp(2.0, 3.4, Hash(id + seed * 7.0)) + Hash(id * 3.0 + seed);
        float a = Hash(floor(clock) + id * 13.0 + seed * 17.0);
        float b = Hash(floor(clock) + 1.0 + id * 13.0 + seed * 17.0);
        return lerp(a, b, smoothstep(0.12, 0.72, frac(clock)));
    }
    float FragmentEnd(float id, float seed)
    {
        return (1.72 + Hash(id * 3.0 + seed) * 0.34) * 0.6;
    }
    float DisplayFadeStart(float seed)
    {
        // Match the first departing module of this particular display layout.
        float variant = fmod(floor(seed + 0.5), 9.0);
        float start = min(1.212, FragmentEnd(1.0, seed));
        if (variant < 0.5)
        {
            for (int id = 2; id <= 12; ++id) start = min(start, FragmentEnd(id, seed));
            start = min(start, FragmentEnd(17.0, seed));
            start = min(start, FragmentEnd(19.0, seed));
        }
        else
        {
            int last = variant < 1.5 ? 6 : (variant < 2.5 ? 8 :
                (variant < 3.5 ? 7 : (variant < 4.5 ? 19 :
                (variant < 5.5 ? 8 : (variant < 6.5 ? 15 : (variant < 7.5 ? 10 : 8))))));
            for (int id = 3; id <= last; ++id) start = min(start, FragmentEnd(id, seed));
        }
        return start;
    }
    // Each information fragment has a separate activity clock and lifetime envelope.
    float FragmentLife(float2 p, float t, float id, float seed)
    {
        float delay = 0.08 + Hash(id + seed * 7.0) * 0.22;
        float appear = smoothstep(delay, delay + 0.06, t);
        float reveal = smoothstep(p.x - 0.05, p.x + 0.05, (t - delay) * 5.0);
        float end = FragmentEnd(id, seed);
        float vanish = 1.0 - smoothstep(end, end + 0.192, t);
        return appear * reveal * vanish;
    }
    float Fragment(float2 p, float t, float id, float seed)
    {
        return FragmentLife(p, t, id, seed) * Activity(t, id, seed);
    }
    // Three-by-five glyphs with a mix of telemetry digits and code-like symbols.
    float Text(float2 p, float2 origin, float2 size, float count, float key, float time, float2 aa)
    {
        float2 u = (p - origin) / size;
        float column = floor(u.x * count);
        float2 cell = float2(frac(u.x * count), u.y);
        float glyph = floor(Hash(column + key * 17.0 + floor(time * 2.5)) * 16.0);
        uint bits = 0;
        if (glyph < 1) bits = 31599u;       // 0, five rows of three bits
        else if (glyph < 2) bits = 9362u;
        else if (glyph < 3) bits = 29671u;
        else if (glyph < 4) bits = 29391u;
        else if (glyph < 5) bits = 23497u;
        else if (glyph < 6) bits = 31183u;
        else if (glyph < 7) bits = 31215u;
        else if (glyph < 8) bits = 29257u;
        else if (glyph < 9) bits = 31727u;
        else if (glyph < 10) bits = 31695u;
        else if (glyph < 11) bits = 23530u;
        else if (glyph < 12) bits = 31140u;
        else if (glyph < 13) bits = 18925u;
        else if (glyph < 14) bits = 31076u;
        else if (glyph < 15) bits = 10922u;
        else bits = 9360u;
        float2 digit = floor(cell * float2(4, 6));
        uint index = (uint)clamp(digit.y, 0.0, 4.0) * 3u + (uint)clamp(digit.x, 0.0, 2.0);
        float ink = (float)((bits >> index) & 1u);
        float2 sub = frac(cell * float2(4, 6));
        float2 edge = aa / size * float2(count * 4, 6);
        ink *= Box(sub - 0.5, float2(0.23, 0.24), min(edge, 0.22));
        ink *= step(digit.x, 2.0) * step(digit.y, 4.0);
        return ink * step(0.0, u.x) * step(u.x, 1.0) * step(0.0, u.y) * step(u.y, 1.0);
    }
};
FScanGlyph g;
float mask = 0.0;
if (AmbientMode > 0.5 && AmbientMode < 1.5)
{
    // The shared seven light layers, stretched horizontally on the small probe cuff.
    float h = saturate((WorldPosition.z - ObjectPosition.z + 5.0) / 10.0);
    float rowV = h * 7.0;
    // Only the horizontal repetition changes: same dots, halo and seven-layer falloff.
    float columns = 40.0;
    float2 cell = float2(frac(UV.x * columns), frac(rowV));
    float2 dotAA = float2(aa.x * columns, max(fwidth(rowV) * 0.65, 0.001));
    float dots = g.SevenDotLayers(cell, dotAA, floor(rowV));
    // The cuff arrives 0.3s after its display; use the display clock for departure.
    float displayAge = t + 0.30;
    float fadeStart = g.DisplayFadeStart(AmbientSeed);
    float probeLife = 1.0 - smoothstep(fadeStart, fadeStart + 0.192, displayAge);
    mask = dots * probeLife * g.CuffReveal(t, h);
    mask *= step(abs(Normal.z), 0.5);
}
else if (AmbientMode < 0.5)
{
    // Seven fixed light rows above the curtain; only the separate arcs rotate.
    float h = saturate((WorldPosition.z - ObjectPosition.z + 12.0) / 24.0);
    float columns = 180.0;
    float rowV = (h - 0.18) / 0.70 * 7.0;
    float row = floor(rowV);
    float2 cell = float2(frac(UV.x * columns), frac(rowV));
    float2 dotAA = float2(aa.x * columns, max(fwidth(rowV) * 0.65, 0.001));
    // Compensate for the cylinder's UV aspect so the player dots are round in world space.
    float dots = g.SevenDotLayers(cell, dotAA, row);
    dots *= smoothstep(0.17, 0.19, h) * (1.0 - smoothstep(0.87, 0.90, h));
    // Smooth grouped brightness pulses, never UV scrolling or hard threshold flashing.
    float pulse = g.DotPulse(t, row);
    float dotLife = g.DotLife(t);
    float railU = UV.x + t * (28.0 / 360.0);
    float sector = frac(railU * 4.0);
    float railGate = smoothstep(0.015, 0.025, sector) * (1.0 - smoothstep(0.92, 0.93, sector));
    float hAA = max(fwidth(h) * 0.65, 0.001);
    float rail = (1.0 - smoothstep(0.009, 0.009 + hAA, abs(h - 0.945))) * railGate;
    float companionRail = (1.0 - smoothstep(0.004, 0.004 + hAA, abs(h - 0.995))) * railGate * 0.23;
    float ticks = g.Box(float2(frac(railU * 24.0) - 0.5, h - 0.97),
        float2(0.025, 0.023), float2(aa.x * 24.0, hAA));
    float tickFoot = g.Box(float2(frac(railU * 24.0) - 0.5, h - 0.946),
        float2(0.06, 0.005), float2(aa.x * 24.0, hAA));
    float curtain = pow(1.0 - smoothstep(0.04, 0.44, h), 1.6) * 0.18;
    curtain *= smoothstep(0.0, 0.025, h);
    float lowerEdge = (1.0 - smoothstep(0.005, 0.005 + hAA, abs(h - 0.035))) * 0.28;
    float railLife = 1.0 - smoothstep(1.65, 2.55, t);
    float main = max(dots * pulse * dotLife, max(max(rail, companionRail), max(ticks * 0.85, tickFoot * 0.65)) * railLife);
    main = max(main, max(curtain * dotLife * pulse, lowerEdge * railLife));
    main *= g.CuffReveal(t, h);
    mask = main;
    mask *= step(abs(Normal.z), 0.5);
}
else if (AmbientMode < 2.5)
{
    // A thin, pale shaft: taper and fade vertically rather than a solid yellow rod.
    float height = saturate((WorldPosition.z - ObjectPosition.z + 32.5) / 65.0);
    mask = 0.30 * pow(1.0 - height, 1.35);
    mask *= smoothstep(0.03, 0.18, t) * (1.0 - smoothstep(1.02, 1.47, t));
    mask *= step(abs(Normal.z), 0.5);
}
else
{
    // Nine distinct open layouts. Empty pixels stay transparent, never a filled monitor.
    float variant = fmod(floor(AmbientSeed + 0.5), 9.0);
    float seed = AmbientSeed;
    float grow = lerp(0.86, 1.0, smoothstep(0.06, 0.28, t));
    // The upright engine plane faces the camera with both texture axes reversed.
    float2 p = (1.0 - UV - float2(0.5, 0.66)) / grow + float2(0.5, 0.66);
    // Only a narrow refresh strip slips sideways, not the entire panel.
    float strip = exp(-pow((p.y - frac(t * 0.52 + seed * 0.13)) * 90.0, 2.0));
    p.x += strip * 0.002 * sin(t * 61.0 + seed);
    float frame = 0;
    float badge = 0;
    float data = 0;
    if (variant < 0.5)
    {
        // Tall log: a small code tile, dense narrow data, a ruler and detached status cells.
        frame = g.Line(p, float2(0.28, 0.11), float2(0.71, 0.11), 0.002, aa);
        frame = max(frame, g.Line(p, float2(0.29, 0.16), float2(0.29, 0.34), 0.0015, aa));
        frame = max(frame, g.Line(p, float2(0.29, 0.34), float2(0.34, 0.34), 0.0015, aa));
        badge = g.Outline(p - float2(0.35, 0.23), float2(0.037, 0.063), 0.002, aa);
        float2 tile = frac((p - float2(0.32, 0.18)) * float2(150, 120));
        badge = max(badge, g.Box(p - float2(0.35, 0.23), float2(0.030, 0.053), aa)
            * g.Box(tile - 0.5, float2(0.21, 0.21), aa * float2(150, 120))
            * step(0.46, g.Hash(floor(p.x * 150) + floor(p.y * 120) * 19 + seed)) * 0.75);
        for (int r = 0; r < 11; ++r)
        {
            float y = 0.18 + r * 0.054;
            float len = lerp(0.19, 0.34, g.Hash(r + seed));
            float rowInk = g.Text(p, float2(0.42, y), float2(len, 0.030), floor(len * 65), r + seed, t + r * 0.3, aa);
            // A block of rows refreshes together, with quieter independent row activity.
            // This keeps a distant log readable as modules, not a field of tiny noise.
            float rowLife = g.FragmentLife(p, t, r + 2, seed);
            float block = g.Activity(t, 50 + floor(r / 4.0), seed);
            float rowActivity = lerp(1.0, g.Activity(t, r + 2, seed), 0.35);
            data = max(data, rowInk * rowLife * block * rowActivity);
        }
        float ruler = g.Box(p - float2(0.50, 0.84), float2(0.21, 0.014), aa)
            * g.Box(float2(frac(p.x * 100) - 0.5, 0), float2(0.055, 1), aa * float2(100, 1));
        // A narrow cursor traverses the ruler independently from the data rows.
        float cursor = g.Box(p - float2(0.29 + frac(t * 0.70 + seed * 0.19) * 0.42, 0.84),
            float2(0.00385, 0.019), aa) * g.Hold(t);
        ruler = max(ruler, cursor);
        data = max(data, ruler * g.Fragment(p, t, 17, seed) * 0.65);
        data = max(data, g.Text(p, float2(0.31, 0.89), float2(0.32, 0.027), 19, seed + 22, 0, aa)
            * g.Fragment(p, t, 19, seed) * 0.65);
    }
    else if (variant < 1.5)
    {
        // Wide status strips: each bar has its own fill, ticks, label and update rhythm.
        frame = g.Line(p, float2(0.10, 0.24), float2(0.75, 0.24), 0.002, aa);
        badge = g.Text(p, float2(0.12, 0.28), float2(0.26, 0.04), 12, seed + 5, 0, aa);
        for (int r = 0; r < 4; ++r)
        {
            float y = 0.41 + r * 0.105;
            float len = 0.23 + g.Hash(seed * 3 + r) * 0.29;
            float rowInk = g.Text(p, float2(0.12, y - 0.015), float2(0.16, 0.036), 9, r + seed, t * 0.5, aa)
                * g.Fragment(p, t, r + 3, seed);
            float fill = lerp(1.0, lerp(0.58, 1.0, g.Update(t, r + 23, seed)), g.Hold(t));
            float bar = g.Box(p - float2(0.36 + len * fill * 0.5, y), float2(len * fill * 0.5, 0.00495), aa);
            float notches = g.Box(float2(frac(p.x * 92) - 0.5, 0), float2(0.09, 1), aa * float2(92, 1));
            float barSweep = exp(-pow((p.x - 0.36 - frac(t * 1.2 + r * 0.27 + seed * 0.13) * len) * 65.0, 2.0));
            bar *= lerp(0.62, 1.0, max(notches, barSweep * g.Hold(t)));
            // Keep the original entrance/exit grouping; split clocks only while holding.
            float life = g.FragmentLife(p, t, r + 3, seed);
            rowInk = max(rowInk, bar * life * g.Activity(t, r + 23, seed));
            rowInk = max(rowInk, g.Outline(p - float2(0.86, y), float2(0.012, 0.018), 0.002, aa)
                * life * g.Activity(t, r + 43, seed));
            data = max(data, rowInk);
        }
        frame = max(frame, g.Line(p, float2(0.12, 0.84), float2(0.30, 0.84), 0.001, aa) * 0.5);
    }
    else if (variant < 2.5)
    {
        // Sparse circuit diagram: connected nodes and disconnected caption clusters.
        float2 a = float2(0.19, 0.63), b = float2(0.39, 0.63);
        float2 c = float2(0.52, 0.38), d = float2(0.80, 0.38);
        frame = g.Line(p, a, b, 0.0014, aa) * lerp(1.0, g.Activity(t, 31, seed), 0.55);
        frame = max(frame, g.Line(p, b, c, 0.0014, aa) * lerp(1.0, g.Activity(t, 32, seed), 0.55));
        frame = max(frame, g.Line(p, c, d, 0.0014, aa) * lerp(1.0, g.Activity(t, 33, seed), 0.55));
        frame = max(frame, g.Line(p, float2(0.39, 0.63), float2(0.39, 0.78), 0.001, aa)
            * lerp(1.0, g.Activity(t, 34, seed), 0.55));
        frame = max(frame, g.Line(p, float2(0.39, 0.78), float2(0.69, 0.78), 0.001, aa)
            * lerp(1.0, g.Activity(t, 35, seed), 0.55));
        for (int r = 0; r < 3; ++r)
        {
            float2 pos = r == 0 ? a : (r == 1 ? c : d);
            float nodeInk = g.Outline(p - pos, float2(0.012, 0.020), 0.002, aa);
            nodeInk = max(nodeInk, g.Box(p - pos, float2(0.003, 0.005), aa));
            data = max(data, nodeInk * g.Fragment(p, t, r + 3, seed));
        }
        badge = g.Text(p, float2(0.51, 0.24), float2(0.29, 0.039), 13, seed, 0, aa);
        data = max(data, g.Text(p, float2(0.53, 0.30), float2(0.18, 0.028), 10, seed + 5, t, aa)
            * g.Fragment(p, t, 6, seed) * 0.7);
        data = max(data, g.Text(p, float2(0.13, 0.70), float2(0.17, 0.029), 8, seed + 8, t, aa)
            * g.Fragment(p, t, 7, seed));
        data = max(data, g.Text(p, float2(0.46, 0.82), float2(0.25, 0.027), 13, seed + 9, 0, aa)
            * g.Fragment(p, t, 8, seed) * 0.6);
    }
    else if (variant < 3.5)
    {
        // Compact summary badge: asymmetric emblem, a bold readout, small separate cells.
        frame = g.Line(p, float2(0.20, 0.37), float2(0.64, 0.37), 0.0015, aa);
        frame = max(frame, g.Line(p, float2(0.20, 0.37), float2(0.20, 0.65), 0.0015, aa));
        badge = g.Outline(p - float2(0.29, 0.52), float2(0.060, 0.095), 0.003, aa);
        badge = max(badge, g.Line(p, float2(0.25, 0.58), float2(0.29, 0.46), 0.006, aa));
        badge = max(badge, g.Line(p, float2(0.29, 0.46), float2(0.33, 0.58), 0.006, aa));
        badge = max(badge, g.Line(p, float2(0.27, 0.54), float2(0.32, 0.54), 0.004, aa));
        data = g.Text(p, float2(0.39, 0.46), float2(0.25, 0.066), 8, seed, t * 0.4, aa)
            * g.Fragment(p, t, 3, seed);
        data = max(data, g.Text(p, float2(0.40, 0.57), float2(0.29, 0.028), 16, seed + 2, 0, aa)
            * g.Fragment(p, t, 4, seed) * 0.65);
        for (int r = 0; r < 3; ++r)
        {
            float x = 0.40 + r * 0.10;
            float cellInk = g.Outline(p - float2(x + 0.03, 0.69), float2(0.03, 0.027), 0.0015, aa);
            cellInk = max(cellInk, g.Box(p - float2(x + 0.03, 0.69), float2(0.018, 0.0022), aa) * 0.6);
            data = max(data, cellInk * g.Fragment(p, t, r + 5, seed));
        }
    }
    else if (variant < 4.5)
    {
        // Spectrum analyzer: detached header, a notched baseline and independently sampling bins.
        frame = g.Line(p, float2(0.12, 0.25), float2(0.84, 0.25), 0.0015, aa);
        frame = max(frame, g.Line(p, float2(0.16, 0.70), float2(0.84, 0.70), 0.0015, aa));
        frame = max(frame, g.Line(p, float2(0.12, 0.36), float2(0.12, 0.70), 0.001, aa));
        badge = g.Text(p, float2(0.14, 0.29), float2(0.30, 0.034), 16, seed + 9, 0, aa);
        for (int i = 0; i < 16; ++i)
        {
            float x = 0.18 + i * 0.041;
            float h = lerp(0.07, 0.29, g.Update(t, i + 91, seed));
            float bar = g.Box(p - float2(x, 0.68 - h * 0.5), float2(0.00495, h * 0.5), aa);
            bar *= lerp(0.40, 0.85, g.Box(float2(0, frac(p.y * 85.0) - 0.5),
                float2(1, 0.32), aa * float2(1, 85)));
            float cap = g.Line(p, float2(x - 0.012, 0.68 - h - 0.014),
                float2(x + 0.012, 0.68 - h - 0.014), 0.0015, aa);
            float tick = g.Box(p - float2(x, 0.73), float2(0.0011, 0.012), aa) * 0.45;
            data = max(data, max(bar, max(cap, tick)) * g.Fragment(p, t, i + 3, seed));
        }
        data = max(data, g.Text(p, float2(0.17, 0.79), float2(0.43, 0.027), 25, seed + 12, t, aa)
            * g.Fragment(p, t, 19, seed) * 0.65);
    }
    else if (variant < 5.5)
    {
        // Circular instrument: interrupted concentric arcs, radial ticks and a moving index.
        float2 center = float2(0.35, 0.53);
        float2 q = p - center;
        float theta = atan2(q.y, q.x * 1.583333);
        float angle = frac(theta / 6.283185 + 1.0);
        float arcGate = smoothstep(0.025, 0.035, frac(angle * 3.0))
            * (1.0 - smoothstep(0.86, 0.89, frac(angle * 3.0)));
        float ring = g.Ring(q, 0.215, 0.0015, aa) * arcGate;
        ring = max(ring, g.Ring(q, 0.175, 0.001, aa) * 0.45);
        float r = length(q * float2(1.583333, 1));
        float ticks = pow(saturate(cos(theta * 36.0)), 60.0)
            * smoothstep(0.222, 0.225, r) * (1.0 - smoothstep(0.238, 0.242, r));
        float indexAngle = 0.3 + t * 1.4;
        float2 index = float2(cos(indexAngle) / 1.583333, sin(indexAngle));
        ring = max(ring, g.Line(p, center + index * 0.18, center + index * 0.21, 0.002, aa));
        data = max(ring, ticks * 0.6) * g.Fragment(p, t, 3, seed);
        data = max(data, g.Text(p, center - float2(0.065, 0.015), float2(0.13, 0.043), 5,
            seed + 13, t, aa) * g.Fragment(p, t, 4, seed));
        frame = g.Line(p, float2(0.51, 0.48), float2(0.57, 0.36), 0.001, aa);
        frame = max(frame, g.Line(p, float2(0.57, 0.36), float2(0.84, 0.36), 0.001, aa));
        badge = g.Text(p, float2(0.58, 0.29), float2(0.24, 0.035), 12, seed + 3, 0, aa);
        for (int i = 0; i < 3; ++i)
        {
            float y = 0.45 + i * 0.09;
            float readout = g.Text(p, float2(0.58, y), float2(0.24, 0.029), 13, seed + i, t, aa);
            data = max(data, readout * g.Fragment(p, t, i + 6, seed) * 0.75);
        }
        data = max(data, g.Text(p, float2(0.22, 0.84), float2(0.34, 0.027), 18, seed + 15, 0, aa)
            * g.Fragment(p, t, 5, seed) * 0.55);
    }
    else if (variant < 6.5)
    {
        // Diagnostic matrix: twelve open cells with asynchronous code and sparse indicator pixels.
        frame = g.Line(p, float2(0.15, 0.23), float2(0.77, 0.23), 0.0015, aa);
        frame = max(frame, g.Line(p, float2(0.83, 0.34), float2(0.83, 0.81), 0.001, aa));
        badge = g.Text(p, float2(0.17, 0.27), float2(0.34, 0.035), 18, seed + 6, 0, aa);
        for (int i = 0; i < 12; ++i)
        {
            float2 pos = float2(0.24 + (i % 3) * 0.21, 0.40 + floor(i / 3.0) * 0.105);
            float cell = g.Line(p, pos - float2(0.075, 0.020), pos - float2(0.075, 0.040), 0.001, aa);
            cell = max(cell, g.Line(p, pos - float2(0.075, 0.040), pos + float2(0.015, -0.040), 0.001, aa));
            cell = max(cell, g.Text(p, pos - float2(0.062, 0.007), float2(0.12, 0.031),
                7, seed + i * 7, t * 0.7, aa) * 0.8);
            float status = g.Box(p - pos - float2(0.07, 0.01), float2(0.004, 0.007), aa);
            cell = max(cell, status * lerp(0.20, 0.8, g.Update(t, i + 117, seed)));
            data = max(data, cell * g.Fragment(p, t, i + 3, seed));
        }
        data = max(data, g.Text(p, float2(0.17, 0.87), float2(0.50, 0.027), 29, seed + 23, 0, aa)
            * g.Fragment(p, t, 15, seed) * 0.55);
    }
    else if (variant < 7.5)
    {
        // Stepped process diagram: ports, orthogonal routing and independently refreshing labels.
        badge = g.Text(p, float2(0.18, 0.21), float2(0.35, 0.035), 18, seed + 10, 0, aa);
        frame = g.Line(p, float2(0.16, 0.28), float2(0.77, 0.28), 0.001, aa);
        for (int i = 0; i < 4; ++i)
        {
            float2 pos = float2(0.24 + (i % 2) * 0.38, 0.40 + floor(i / 2.0) * 0.28);
            float port = g.Outline(p - pos, float2(0.043, 0.050), 0.0015, aa);
            port = max(port, g.Box(p - pos, float2(0.012, 0.015), aa) * 0.55);
            port = max(port, g.Line(p, pos + float2(0.047, 0), pos + float2(0.070, 0), 0.002, aa));
            data = max(data, port * g.Fragment(p, t, i + 3, seed));
            float caption = g.Text(p, pos + float2(-0.065, 0.075), float2(0.16, 0.026),
                9, seed + i + 30, t, aa);
            data = max(data, caption * g.Fragment(p, t, i + 7, seed) * 0.7);
            if (i < 3)
            {
                float2 nextPos = float2(0.24 + ((i + 1) % 2) * 0.38,
                    0.40 + floor((i + 1) / 2.0) * 0.28);
                float2 bend = float2(0.43, pos.y);
                float route = g.Line(p, pos + float2(0.075, 0), bend, 0.001, aa);
                route = max(route, g.Line(p, bend, float2(bend.x, nextPos.y), 0.001, aa));
                route = max(route, g.Line(p, float2(bend.x, nextPos.y), nextPos, 0.001, aa));
                frame = max(frame, route * lerp(0.35, 0.75, g.Activity(t, i + 131, seed)));
            }
        }
    }
    else
    {
        // Split telemetry: offset corner brackets, miniature trends and detached status strips.
        badge = g.Text(p, float2(0.15, 0.22), float2(0.28, 0.035), 15, seed + 14, 0, aa);
        frame = g.Line(p, float2(0.14, 0.28), float2(0.87, 0.28), 0.0015, aa);
        for (int i = 0; i < 4; ++i)
        {
            float2 origin = float2(0.16 + (i % 2) * 0.38, 0.36 + floor(i / 2.0) * 0.25);
            float card = g.Line(p, origin, origin + float2(0.07, 0), 0.001, aa);
            card = max(card, g.Line(p, origin, origin + float2(0, 0.12), 0.001, aa));
            card = max(card, g.Text(p, origin + float2(0.015, 0.025), float2(0.22, 0.027),
                12, seed + i * 11, t, aa) * 0.7);
            for (int j = 0; j < 5; ++j)
            {
                float x = 0.025 + j * 0.048;
                float y0 = 0.13 - g.Update(t, i * 7 + j + 151, seed) * 0.055;
                float y1 = 0.13 - g.Update(t, i * 7 + j + 152, seed) * 0.055;
                card = max(card, g.Line(p, origin + float2(x, y0),
                    origin + float2(x + 0.048, y1), 0.0013, aa) * 0.75);
            }
            data = max(data, card * g.Fragment(p, t, i + 3, seed));
        }
        for (int i = 0; i < 2; ++i)
        {
            float y = 0.87 + i * 0.045;
            float stripInk = g.Text(p, float2(0.18, y), float2(0.48, 0.023), 29, seed + i + 43, 0, aa);
            stripInk = max(stripInk, g.Box(p - float2(0.77, y + 0.008), float2(0.055, 0.00165), aa));
            data = max(data, stripInk * g.Fragment(p, t, i + 7, seed) * 0.55);
        }
    }
    float lineDraw = smoothstep(p.x - 0.03, p.x + 0.03, (t - 0.025) * 6.0);
    float lineLife = smoothstep(0.025, 0.065, t) * (1.0 - smoothstep(1.212, 1.416, t));
    frame *= lineDraw * lineLife * 0.60;
    badge *= g.Fragment(p, t, 1, seed);
    mask = max(frame, max(badge * 0.9, data * 0.85));
    // Log and summary displays occasionally refresh as a whole; other layouts
    // retain their independent module clocks. Arrival/departure stay unaffected.
    if (variant < 0.5 || (variant > 2.5 && variant < 3.5))
    {
        mask *= g.Activity(t, 71.0, seed);
    }
    mask *= 0.85;
}
// Decorative probes are quieter; the player's cuff keeps its original opacity.
float probeOpacity = AmbientMode > 2.5 ? 0.50 : (AmbientMode > 0.5 ? 0.30 : 1.0);
return saturate(mask) * probeOpacity * step(0.0, AmbientElapsed);
""")

inputs = []
sources = {}
for name, default in (("AmbientElapsed", 0.6), ("AmbientMode", 0.0), ("AmbientSeed", 0.0)):
    node = (lib.create_material_expression(material, unreal.MaterialExpressionScalarParameter, -400, len(sources) * 120)
            if creating else next(node for node in lib.get_material_expressions(material)
                                  if isinstance(node, unreal.MaterialExpressionScalarParameter)
                                  and str(node.get_editor_property("parameter_name")) == name))
    node.set_editor_property("parameter_name", name)
    node.set_editor_property("default_value", default)
    sources[name] = node
for name, cls in (("UV", unreal.MaterialExpressionTextureCoordinate),
                  ("Normal", unreal.MaterialExpressionPixelNormalWS),
                  ("WorldPosition", unreal.MaterialExpressionWorldPosition),
                  ("ObjectPosition", unreal.MaterialExpressionObjectPositionWS)):
    sources[name] = next((node for node in lib.get_material_expressions(material)
                          if isinstance(node, cls)), None)
    if sources[name] is None:
        sources[name] = lib.create_material_expression(material, cls, -650, len(sources) * 120)
for name in sources:
    entry = unreal.CustomInput()
    entry.set_editor_property("input_name", name)
    inputs.append(entry)
mask.set_editor_property("inputs", inputs)
for name, node in sources.items():
    assert lib.connect_material_expressions(node, "", mask, name)
assert lib.connect_material_property(mask, "", unreal.MaterialProperty.MP_OPACITY)
color = (lib.create_material_expression(material, unreal.MaterialExpressionVectorParameter, 0, -200)
         if creating else next(node for node in lib.get_material_expressions(material)
                               if isinstance(node, unreal.MaterialExpressionVectorParameter)))
color.set_editor_property("parameter_name", "AmbientColor")
color.set_editor_property("default_value", unreal.LinearColor(0.12, 1.4, 2.4, 1))
assert lib.connect_material_property(color, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
band_color = next((node for node in lib.get_material_expressions(material)
                   if isinstance(node, unreal.MaterialExpressionCustom)
                   and str(node.get_editor_property("description")) == "Scan cuff layer color"), None)
if band_color is None:
    band_color = lib.create_material_expression(material, unreal.MaterialExpressionCustom, 0, -350)
band_color.set_editor_property("description", "Scan cuff layer color")
band_color.set_editor_property("output_type", unreal.CustomMaterialOutputType.CMOT_FLOAT3)
band_color.set_editor_property("code", """
if (AmbientMode < 0.5)
{
    float h = saturate((WorldPosition.z - ObjectPosition.z + 12.0) / 24.0);
    // Blue dot/light layers sit below the brighter, near-white cyan rim and tick marks.
    return lerp(AmbientColor * float3(0.18, 0.40, 0.70), float3(0.85, 1.8, 2.1), smoothstep(0.90, 0.93, h));
}
if (AmbientMode < 1.5) return AmbientColor * float3(0.18, 0.40, 0.70);
return AmbientColor;
""")
band_color_sources = {name: sources[name] for name in ("AmbientMode", "WorldPosition", "ObjectPosition")}
band_color_sources["AmbientColor"] = color
band_color_inputs = []
for name in band_color_sources:
    entry = unreal.CustomInput()
    entry.set_editor_property("input_name", name)
    band_color_inputs.append(entry)
band_color.set_editor_property("inputs", band_color_inputs)
for name, node in band_color_sources.items():
    assert lib.connect_material_expressions(node, "", band_color, name)
assert lib.connect_material_property(band_color, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
rise = next((node for node in lib.get_material_expressions(material)
             if isinstance(node, unreal.MaterialExpressionCustom)
             and str(node.get_editor_property("description")) == "Hologram display rise"), None)
if rise is None:
    rise = lib.create_material_expression(material, unreal.MaterialExpressionCustom, 0, 300)
rise.set_editor_property("description", "Hologram display rise")
rise.set_editor_property("output_type", unreal.CustomMaterialOutputType.CMOT_FLOAT3)
rise.set_editor_property("code", """
// Driven directly by ScanDisplayRiseCurve; do not remap or clamp the edited value.
return float3(0, 0, -18.0 * (1.0 - AmbientDisplayRise) * step(2.5, AmbientMode));
""")
rise_parameter = next((node for node in lib.get_material_expressions(material)
                       if isinstance(node, unreal.MaterialExpressionScalarParameter)
                       and str(node.get_editor_property("parameter_name")) == "AmbientDisplayRise"), None)
if rise_parameter is None:
    rise_parameter = lib.create_material_expression(material, unreal.MaterialExpressionScalarParameter, -400, 900)
rise_parameter.set_editor_property("parameter_name", "AmbientDisplayRise")
rise_parameter.set_editor_property("default_value", 1.0)
sources["AmbientDisplayRise"] = rise_parameter
rise_inputs = []
for name in ("AmbientDisplayRise", "AmbientMode"):
    entry = unreal.CustomInput()
    entry.set_editor_property("input_name", name)
    rise_inputs.append(entry)
rise.set_editor_property("inputs", rise_inputs)
for name in ("AmbientDisplayRise", "AmbientMode"):
    assert lib.connect_material_expressions(sources[name], "", rise, name)
assert lib.connect_material_property(rise, "", unreal.MaterialProperty.MP_WORLD_POSITION_OFFSET)
errors = lib.recompile_material(material)
assert not errors, errors
if unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).is_in_play_in_editor():
    print("Updated live preview; save", PATH, "after ending PIE")
else:
    assert unreal.EditorAssetLibrary.save_loaded_asset(material, only_if_is_dirty=False)
    print("Saved", PATH)
