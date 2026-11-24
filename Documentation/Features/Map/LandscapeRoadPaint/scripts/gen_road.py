# Runs inside the Unreal Editor (via UE_MCP_Bridge execute_python). run_road_paint.js prepends:
#   ROAD = "Road_North_Connector"   # spline actor label
#   SCALE = 1.0                     # road width / 450cm; every lateral distance below scales with it
#   LANDSCAPE = "Landscape"         # target landscape label
# Output (variable `result`): JSON with the road's quad region, per-vertex distance to the spline, influence mask
# and base-layer ("Layer") paint weights. Heights are never produced or written.
import unreal, json, math, struct, base64

acts = unreal.EditorLevelLibrary.get_all_level_actors()
road = [a for a in acts if a.get_actor_label() == ROAD][0]
land = [a for a in acts if isinstance(a, unreal.Landscape) and a.get_actor_label() == LANDSCAPE][0]
src = road.get_components_by_class(unreal.SplineComponent)[0]
WS = unreal.SplineCoordinateSpace.WORLD
L = src.get_spline_length()
pts = [src.get_location_at_distance_along_spline(min(L, i * 50.0), WS) for i in range(int(L / 50) + 2)]
pts = [(p.x, p.y) for p in pts]
cum = [0.0]
for k in range(len(pts) - 1):
    cum.append(cum[-1] + math.hypot(pts[k + 1][0] - pts[k][0], pts[k + 1][1] - pts[k][1]))

S = SCALE
HALF = 350.0 * S          # painted half width (road width 450 -> 350cm; the paint is a little wider than the PCG groove)


# ---- deterministic value noise (world-space, so neighbouring roads line up) ----
def h2(ix, iy, seed):
    n = (ix * 374761393 + iy * 668265263 + seed * 144269504) & 0xFFFFFFFF
    n = ((n ^ (n >> 13)) * 1274126177) & 0xFFFFFFFF
    return ((n ^ (n >> 16)) & 0xFFFF) / 65535.0


def vnoise(x, y, seed):
    ix, iy = math.floor(x), math.floor(y); fx, fy = x - ix, y - iy
    ux, uy = fx * fx * (3 - 2 * fx), fy * fy * (3 - 2 * fy)
    a, b = h2(ix, iy, seed), h2(ix + 1, iy, seed)
    c, d = h2(ix, iy + 1, seed), h2(ix + 1, iy + 1, seed)
    return a + (b - a) * ux + (c - a) * uy + (a - b - c + d) * ux * uy


def fbm(x, y, seed, oct=3):
    s, amp, norm = 0.0, 1.0, 0.0
    for o in range(oct):
        s += vnoise(x, y, seed + o * 31) * amp; norm += amp; x *= 2.03; y *= 2.03; amp *= 0.5
    return s / norm


def sat(x): return max(0.0, min(1.0, x))


def ss(e0, e1, x):
    t = sat((x - e0) / (e1 - e0)); return t * t * (3 - 2 * t)


# ---- nearest point on the spline polyline (spatial hash) ----
CELL = 2000.0 * max(1.0, S)
PAD = 1500.0 * S
grid = {}
for k in range(len(pts) - 1):
    ax, ay = pts[k]; bx, by = pts[k + 1]
    for gx in range(int(math.floor((min(ax, bx) - PAD) / CELL)), int(math.floor((max(ax, bx) + PAD) / CELL)) + 1):
        for gy in range(int(math.floor((min(ay, by) - PAD) / CELL)), int(math.floor((max(ay, by) + PAD) / CELL)) + 1):
            grid.setdefault((gx, gy), []).append(k)


def closest(px, py):
    cand = grid.get((int(math.floor(px / CELL)), int(math.floor(py / CELL))))
    if not cand: return None
    best = None
    for k in cand:
        ax, ay = pts[k]; bx, by = pts[k + 1]
        dx, dy = bx - ax, by - ay
        ll = dx * dx + dy * dy
        t = sat(((px - ax) * dx + (py - ay) * dy) / max(ll, 1e-6))
        d2 = (px - ax - t * dx) ** 2 + (py - ay - t * dy) ** 2
        if best is None or d2 < best[0]:
            best = (d2, k, t, 1.0 if (dx * (py - ay) - dy * (px - ax)) > 0 else -1.0)
    d2, k, t, side = best
    return math.sqrt(d2) * side, cum[k] + t * (cum[k + 1] - cum[k])


lo = land.get_actor_location(); sc = land.get_actor_scale3d()
margin = HALF * 1.15 + 900 * S
xs = [p[0] for p in pts]; ys = [p[1] for p in pts]
minX = int(math.floor((min(xs) - margin - lo.x) / sc.x)); maxX = int(math.ceil((max(xs) + margin - lo.x) / sc.x))
minY = int(math.floor((min(ys) - margin - lo.y) / sc.y)); maxY = int(math.ceil((max(ys) + margin - lo.y) / sc.y))
W = maxX - minX + 1; H = maxY - minY + 1
dist = [65535] * (W * H)
infl = bytearray(W * H)
LN = ["Asphalt", "Soil", "SoilPuddle", "AsphaltPuddle", "Dirt_Fine_02"]
wl = {k: bytearray(W * H) for k in LN}
for k in range(W * H): wl["Asphalt"][k] = 255
PUD_K = 0.95   # puddle brush strength before the 50cm blur -> final puddle share peaks near 0.75
touched = 0
for j in range(H):
    wy = lo.y + (minY + j) * sc.y
    for i in range(W):
        wx = lo.x + (minX + i) * sc.x
        r = closest(wx, wy)
        if r is None: continue
        t, s = r
        if abs(t) > margin: continue
        # per-side width that wanders along the road (0.75..1.15 x HALF), blended across the centre line
        wl_, wr_ = fbm(s / 900.0, 3.7, 11), fbm(s / 900.0, 9.1, 11)
        w = HALF * (0.75 + 0.4 * (wl_ + (wr_ - wl_) * ss(-150.0 * S, 150.0 * S, t)))
        d = abs(t) + (fbm(wx / 260.0, wy / 260.0, 23) - 0.5) * 160.0 * S          # ragged edge
        core = 1.0 - ss(w - 60 * S, w + 170 * S, d)                                 # road surface
        fringe = (1.0 - ss(w + 100 * S, w + (100 + 150 + 250 * fbm(s / 500.0, 1.3, 41)) * S, d)) * (1.0 - core)
        if core <= 0.002 and fringe <= 0.002: continue
        rc = 0.42 * w + (fbm(s / 700.0, 5.5, 53) - 0.5) * 80.0 * S                 # wheel ruts
        rut = max(math.exp(-((t - rc) / (70.0 * S)) ** 2), math.exp(-((t + rc) / (70.0 * S)) ** 2)) * core
        rut *= 0.55 + 0.45 * fbm(s / 400.0, 2.2, 61)
        edge = ss(0.45 * w, w, abs(t))
        n_fine = fbm(wx / 520.0, wy / 520.0, 71)
        n_soil = fbm(wx / 360.0, wy / 360.0, 83)
        n_asph = fbm(wx / 430.0, wy / 430.0, 97)
        n_pud = fbm(wx / 280.0, wy / 280.0, 109)
        fine = sat(core * (0.35 + 0.45 * sat(n_fine * 1.9 - 0.55)) * (1.0 - 0.5 * rut) * (1.0 - ss(0.7, 1.05, abs(t) / w)))
        remnant = core * ss(0.42, 0.62, n_asph) * (1.0 - 0.5 * edge)   # broken old asphalt patches
        halo = core * ss(0.34, 0.50, n_asph) * (1.0 - 0.5 * edge)      # buffer ring around the patches
        fine = max(fine, halo * (1.0 - remnant) * 0.45 * (0.5 + n_fine))
        soil = sat(core * sat(n_soil * 2.0 - 0.95) * 0.85 + rut * 0.55 + fringe * 0.45 * sat(n_soil * 2.0 - 0.6))
        soil = max(soil, halo * (1.0 - remnant) * 0.75)
        pud = sat(ss(0.50, 0.72, n_pud) * ss(0.12, 0.65, rut) + ss(0.58, 0.78, n_pud) * remnant)
        # overlay order: Fine -> Soil -> asphalt patch, then puddles on top
        wv = {"Asphalt": 1.0, "Soil": 0.0, "SoilPuddle": 0.0, "AsphaltPuddle": 0.0, "Dirt_Fine_02": 0.0}
        for ln, al in (("Dirt_Fine_02", fine), ("Soil", soil), ("Asphalt", remnant)):
            for k in wv: wv[k] *= (1.0 - al)
            wv[ln] += al
        for k in wv: wv[k] *= (1.0 - PUD_K * pud)
        wv["SoilPuddle"] += PUD_K * pud * (1.0 - remnant); wv["AsphaltPuddle"] += PUD_K * pud * remnant
        # the PCG road layer subtracts Asphalt and adds Soil on top of this: asphalt gets headroom, the rest a boost
        k_boost = 1.0 + 0.6 * core
        pa = ss(0.0, 0.8, remnant)
        idx = j * W + i
        dist[idx] = min(65534, int(abs(t)))
        infl[idx] = int(round(ss(0.0, 0.25, core + fringe) * 255))
        for ln in LN:
            if ln == "Asphalt": v = wv[ln] + 0.6 * remnant * remnant
            elif ln in ("SoilPuddle", "AsphaltPuddle"): v = wv[ln]          # target share; solved against PCG later
            else: v = wv[ln] * k_boost * (1.0 - pa)
            wl[ln][idx] = int(round(sat(v) * 255))
        touched += 1
result = json.dumps({"region": {"minX": minX, "minY": minY, "maxX": maxX, "maxY": maxY},
                     "dist": base64.b64encode(struct.pack("<%dH" % len(dist), *dist)).decode(),
                     "infl": base64.b64encode(bytes(infl)).decode(),
                     "weights": {k: base64.b64encode(bytes(v)).decode() for k, v in wl.items()},
                     "info": "%s W=%d H=%d touched=%d" % (ROAD, W, H, touched)})
