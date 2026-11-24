#!/usr/bin/env node
// Paints the road surface of every Road_* spline onto the base edit layer of the FutureSlums landscape.
// Weights only - heights are never written. Needs the editor running with UE_MCP_Bridge (see README).
//
//   node run_road_paint.js --road-width 450 --dry-run      # compute + report, write nothing
//   node run_road_paint.js --road-width 900                # compute, back up, write, verify, save
//
// Options: --road-width <cm> (default 450)  --roads <prefix or a,b,c> (default Road_)
//          --landscape <label> (Landscape)  --edit-layer <name> (Layer)  --pcg-layer <name> (SlumRoad_SlumRoadNetwork)
//          --out <dir> (Saved/LandscapeRoadPaint/<timestamp>)  --dry-run  --no-save
const fs = require('fs'), path = require('path'), { execFileSync } = require('child_process');

const args = process.argv.slice(2), opt = (n, d) => { const i = args.indexOf('--' + n); return i < 0 ? d : (args[i + 1] && !args[i + 1].startsWith('--') ? args[i + 1] : true) };
const ROAD_WIDTH = +opt('road-width', 450), SCALE = ROAD_WIDTH / 450;
const ROADS = String(opt('roads', 'Road_')), LANDSCAPE = String(opt('landscape', 'Landscape'));
const EDIT_LAYER = String(opt('edit-layer', 'Layer')), PCG_LAYER = String(opt('pcg-layer', 'SlumRoad_SlumRoadNetwork'));
const DRY = !!opt('dry-run', false), NO_SAVE = !!opt('no-save', false);
const HERE = __dirname, PROJECT = path.resolve(HERE, '../../../../..');
const OUT = path.resolve(String(opt('out', path.join(PROJECT, 'Saved/LandscapeRoadPaint', new Date().toISOString().replace(/[:.]/g, '-')))));
fs.mkdirSync(path.join(OUT, 'roads'), { recursive: true });
const LAYERS = ['Asphalt', 'Soil', 'SoilPuddle', 'AsphaltPuddle', 'Dirt_Fine_02'];
const log = (...a) => { console.log(...a); fs.appendFileSync(path.join(OUT, 'log.txt'), a.join(' ') + '\n') };

function bridge(method, params) {
  const f = path.join(OUT, '_req.json'); fs.writeFileSync(f, JSON.stringify(params));
  const raw = execFileSync('node', [path.join(HERE, 'uepy.js'), method, '@' + f], { maxBuffer: 4e9 }).toString();
  const j = JSON.parse(raw); if (j && j.success === false) throw new Error(method + ': ' + (j.error || raw.slice(0, 300))); return j;
}
function py(code) {
  const f = path.join(OUT, '_script.py'); fs.writeFileSync(f, code);
  const j = JSON.parse(execFileSync('node', [path.join(HERE, 'uepy.js'), f, 'result'], { maxBuffer: 4e9 }).toString());
  if (typeof j.result !== 'string' || j.result.startsWith('Traceback')) throw new Error('python failed: ' + String(j.result || j.error).slice(0, 800));
  return j.result;
}
const q = s => JSON.stringify(s);

// 1) roads: load the spline actors through World Partition, list them
const roads = JSON.parse(py(`
import unreal, json
WPL = unreal.WorldPartitionBlueprintLibrary
want = ${q(ROADS)}
names = [n for n in want.split(",") if n]
def match(l): return any(l == n for n in names) if len(names) > 1 or not want.endswith("_") else l.startswith(want)
d = [x for x in WPL.get_actor_descs() if match(str(x.label))]
WPL.load_actors([x.guid for x in d])
acts = unreal.EditorLevelLibrary.get_all_level_actors()
land = [a for a in acts if isinstance(a, unreal.Landscape) and a.get_actor_label() == ${q(LANDSCAPE)}][0]
lo = land.get_actor_location(); sc = land.get_actor_scale3d()
out = []
for a in acts:
    if not match(a.get_actor_label()): continue
    s = a.get_components_by_class(unreal.SplineComponent)
    if not s: continue
    s = s[0]; L = s.get_spline_length()
    p = [s.get_location_at_distance_along_spline(min(L, i * 500.0), unreal.SplineCoordinateSpace.WORLD) for i in range(int(L / 500) + 2)]
    out.append({"label": a.get_actor_label(), "len": L, "bbox": [min(v.x for v in p), min(v.y for v in p), max(v.x for v in p), max(v.y for v in p)]})
result = json.dumps({"roads": out, "lo": [lo.x, lo.y], "sc": [sc.x, sc.y, sc.z], "material": land.get_editor_property("landscape_material").get_name(),
                     "targets": [str(k) for k in land.get_editor_property("target_layers").keys()]})`));
log('road width', ROAD_WIDTH, 'scale', SCALE.toFixed(3), 'roads', roads.roads.length, 'total m', (roads.roads.reduce((a, r) => a + r.len, 0) / 100).toFixed(0));
for (const k of LAYERS) if (!roads.targets.includes(k)) throw new Error(`landscape has no paint layer ${k} (registered: ${roads.targets}) - see README "준비"`);
if (!roads.roads.length) throw new Error('no road splines matched ' + ROADS);

// 2) per-road weights (inside the editor)
const tmpl = fs.readFileSync(path.join(HERE, 'gen_road.py'), 'utf8');
for (const r of roads.roads) {
  const res = py(`ROAD = ${q(r.label)}\nSCALE = ${SCALE}\nLANDSCAPE = ${q(LANDSCAPE)}\n` + tmpl);
  fs.writeFileSync(path.join(OUT, 'roads', r.label + '.json'), res); log('  ', JSON.parse(res).info);
}

// 3) canvas = union of roads + margin; fetch the current base layer and the PCG road layer
const M = (350 * SCALE * 1.15 + 900 * SCALE) + 200, b = roads.roads.reduce((a, r) => [Math.min(a[0], r.bbox[0]), Math.min(a[1], r.bbox[1]), Math.max(a[2], r.bbox[2]), Math.max(a[3], r.bbox[3])], [1e12, 1e12, -1e12, -1e12]);
const C = { minX: Math.floor((b[0] - M - roads.lo[0]) / roads.sc[0]), minY: Math.floor((b[1] - M - roads.lo[1]) / roads.sc[1]), maxX: Math.ceil((b[2] + M - roads.lo[0]) / roads.sc[0]), maxY: Math.ceil((b[3] + M - roads.lo[1]) / roads.sc[1]) };
const W = C.maxX - C.minX + 1, H = C.maxY - C.minY + 1, N = W * H; log('canvas', JSON.stringify(C), N, 'verts');
const hr = bridge('get_landscape_height_region', { actorLabel: LANDSCAPE, region: C, space: 'quad', includeHeights: false, maxVertices: 64000000 });
if (hr.hasUnloadedComponentsInRegion) throw new Error('part of the canvas is not loaded in the editor - load the region first');
const fetchW = (k, layer) => { try { return Buffer.from(bridge('get_landscape_layer_weight_region', { actorLabel: LANDSCAPE, layerName: k, region: C, space: 'quad', editLayer: layer, encoding: 'base64', arrayEncodingLimit: 64000000, maxVertices: 64000000 }).weightsBase64, 'base64') } catch (e) { return null } };
const E = {}, P = {}; for (const k of LAYERS) { E[k] = fetchW(k, EDIT_LAYER); if (!E[k]) throw new Error('cannot read base layer ' + k); P[k] = fetchW(k, PCG_LAYER) || Buffer.alloc(N) }

// 4) merge roads (nearest road wins at junctions), blur 50cm x scale, composite inside the road influence only
const mine = {}; for (const k of LAYERS) mine[k] = new Float32Array(N); mine.Asphalt.fill(255);
const dist = new Uint16Array(N).fill(65535), infl = new Float32Array(N);
for (const r of roads.roads) {
  const o = JSON.parse(fs.readFileSync(path.join(OUT, 'roads', r.label + '.json'), 'utf8')), w = o.region.maxX - o.region.minX + 1, h = o.region.maxY - o.region.minY + 1;
  const d = Buffer.from(o.dist, 'base64'), inf = Buffer.from(o.infl, 'base64'), B = {}; for (const k of LAYERS) B[k] = Buffer.from(o.weights[k], 'base64');
  for (let y = 0; y < h; y++) for (let x = 0; x < w; x++) {
    const cx = o.region.minX + x - C.minX, cy = o.region.minY + y - C.minY; if (cx < 0 || cy < 0 || cx >= W || cy >= H) continue;
    const s = y * w + x, t = cy * W + cx, dd = d.readUInt16LE(s * 2); if (inf[s] === 0 || dd >= dist[t]) continue;
    dist[t] = dd; infl[t] = inf[s]; for (const k of LAYERS) mine[k][t] = B[k][s];
  }
}
function blur(a, sigma) {
  const rad = Math.ceil(sigma * 3), k = []; let ks = 0; for (let i = -rad; i <= rad; i++) { const v = Math.exp(-i * i / (2 * sigma * sigma)); k.push(v); ks += v } for (let i = 0; i < k.length; i++) k[i] /= ks;
  const t = new Float32Array(N);
  for (let y = 0; y < H; y++) for (let x = 0; x < W; x++) { let s = 0; for (let j = -rad; j <= rad; j++) s += a[y * W + Math.min(W - 1, Math.max(0, x + j))] * k[j + rad]; t[y * W + x] = s }
  for (let y = 0; y < H; y++) for (let x = 0; x < W; x++) { let s = 0; for (let j = -rad; j <= rad; j++) s += t[Math.min(H - 1, Math.max(0, y + j)) * W + x] * k[j + rad]; a[y * W + x] = s }
}
const SIGMA = 2 * SCALE; for (const k of LAYERS) blur(mine[k], SIGMA); blur(infl, SIGMA);
// 5) puddle share solve: the PCG layer adds Soil / subtracts Asphalt after us, so pick puddle weights that land on target
const O = {}; for (const k of LAYERS) O[k] = Buffer.alloc(N);
for (let i = 0; i < N; i++) {
  const a = Math.min(1, infl[i] / 255), B = {}; for (const k of LAYERS) B[k] = E[k][i] * (1 - a) + mine[k][i] * a;
  const fS = a > 0.001 ? B.SoilPuddle / 255 : 0, fA = a > 0.001 ? B.AsphaltPuddle / 255 : 0, F = fS + fA;
  let sc = 1, xs = B.SoilPuddle, xa = B.AsphaltPuddle;
  if (F > 0.002 && F < 0.98) {
    const calc = m => { let rest = Math.max(0, B.Asphalt * m - P.Asphalt[i]); for (const k of ['Soil', 'Dirt_Fine_02']) rest += Math.min(255, B[k] * m + P[k][i]); const T = rest / (1 - F); return [fS * T - P.SoilPuddle[i], fA * T - P.AsphaltPuddle[i]] };
    [xs, xa] = calc(1);
    if (xs > 255 || xa > 255) { let lo = 0.45, hi = 1; for (let it = 0; it < 24; it++) { const m = (lo + hi) / 2, [s1, a1] = calc(m); if (s1 <= 255 && a1 <= 255) lo = m; else hi = m } sc = lo;[xs, xa] = calc(lo) }
  }
  O.SoilPuddle[i] = Math.max(0, Math.min(255, Math.round(xs))); O.AsphaltPuddle[i] = Math.max(0, Math.min(255, Math.round(xa)));
  for (const k of ['Asphalt', 'Soil', 'Dirt_Fine_02']) O[k][i] = Math.max(0, Math.min(255, Math.round(B[k] * sc)));
}
for (const k of LAYERS) fs.writeFileSync(path.join(OUT, 'base_' + k + '.bin'), O[k]);

// 6) report the merged (base + PCG, normalised) result on the road
function report(get) {
  const F = {}; for (const k of LAYERS) F[k] = new Float32Array(N);
  for (let i = 0; i < N; i++) { const v = {}; v.Asphalt = Math.max(0, get('Asphalt', i) - P.Asphalt[i]); for (const k of LAYERS.slice(1)) v[k] = Math.min(255, get(k, i) + P[k][i]); let t = 0; for (const k of LAYERS) t += v[k]; if (t > 0) for (const k of LAYERS) F[k][i] = v[k] / t }
  let n = 0; const sum = {}, hard = {}; for (const k of LAYERS) { sum[k] = 0; hard[k] = 0 }
  for (let i = 0; i < N - W - 1; i++) { if (infl[i] <= 128) continue; n++; for (const k of LAYERS) { sum[k] += F[k][i]; for (const j of [i + 1, i + W]) if (Math.abs(F[k][i] - F[k][j]) > 0.35) hard[k]++ } }
  log('road verts', n); for (const k of LAYERS) log('  ' + k.padEnd(14), 'mean', (sum[k] / n).toFixed(2), 'hardEdges', hard[k]);
}
log('-- predicted result'); report((k, i) => O[k][i]);
if (DRY) { log('dry run: nothing written. output in', OUT); process.exit(0) }

// 7) back up the landscape packages, write, verify, save
const pk = JSON.parse(py(`
import unreal, json
acts = unreal.EditorLevelLibrary.get_all_level_actors()
land = [a for a in acts if isinstance(a, unreal.Landscape) and a.get_actor_label() == ${q(LANDSCAPE)}][0]
mat = land.get_editor_property("landscape_material")
result = json.dumps(sorted({a.get_package().get_name() for a in acts if isinstance(a, unreal.LandscapeProxy) and a.get_editor_property("landscape_material") == mat}))`));
const bk = path.join(OUT, 'backup'); for (const p of pk) { const f = path.join(PROJECT, p.replace(/^\/Game\//, 'Content/') + '.uasset'); if (!fs.existsSync(f)) continue; const d = path.join(bk, path.relative(PROJECT, f)); fs.mkdirSync(path.dirname(d), { recursive: true }); fs.copyFileSync(f, d) }
log('backed up', pk.length, 'landscape packages to', bk);
for (const k of LAYERS) { bridge('set_landscape_layer_weight_region', { actorLabel: LANDSCAPE, layerName: k, region: C, space: 'quad', editLayer: EDIT_LAYER, maxVertices: 64000000, weightsBase64: O[k].toString('base64') }); log('wrote', k) }
py(`import unreal\nland = [a for a in unreal.EditorLevelLibrary.get_all_level_actors() if isinstance(a, unreal.Landscape) and a.get_actor_label() == ${q(LANDSCAPE)}][0]\nland.force_layers_full_update()\nresult = "ok"`);
let mism = 0; for (const k of LAYERS) { const rb = fetchW(k, EDIT_LAYER); for (let i = 0; i < N; i++) if (rb[i] !== O[k][i]) mism++ } log('readback mismatches', mism);
const M2 = {}; for (const k of LAYERS) M2[k] = fetchW(k);   // merged (all edit layers)
log('-- actual merged result'); { const F = M2; let n = 0; const sum = {}; for (const k of LAYERS) sum[k] = 0; for (let i = 0; i < N; i++) { if (infl[i] <= 128) continue; n++; for (const k of LAYERS) sum[k] += F[k][i] / 255 } for (const k of LAYERS) log('  ' + k.padEnd(14), 'mean', (sum[k] / n).toFixed(2)) }
if (!NO_SAVE) log('save', py(`
import unreal
acts = unreal.EditorLevelLibrary.get_all_level_actors()
land = [a for a in acts if isinstance(a, unreal.Landscape) and a.get_actor_label() == ${q(LANDSCAPE)}][0]
mat = land.get_editor_property("landscape_material")
dirty = {p.get_name() for p in unreal.EditorLoadingAndSavingUtils.get_dirty_content_packages() + unreal.EditorLoadingAndSavingUtils.get_dirty_map_packages()}
pk = [p for p in {a.get_package() for a in acts if isinstance(a, unreal.LandscapeProxy) and a.get_editor_property("landscape_material") == mat} if p.get_name() in dirty]
result = "saved %d landscape packages ok=%s" % (len(pk), unreal.EditorLoadingAndSavingUtils.save_packages(pk, True) if pk else None)`));
log('done. output + backup in', OUT);
