// Each cell contains a face; each eye independently samples its half of that face.
float aspect = max(Aspect, 0.0001);
float2 p = (UV - Center.xy) * float2(aspect, 1);
float a = radians(Rotation);
p = float2(cos(a) * p.x + sin(a) * p.y, -sin(a) * p.x + cos(a) * p.y);
float2 local = p / (max(HalfSize.xy, 0.0001) * float2(aspect, 1));
float2 source = local * ReferenceHalfSize.xy + float2(EyeSide < 0.5 ? 0.28125 : 0.71875, 0.5);
float visible = step(0, source.y) * step(source.y, 1);
visible *= EyeSide < 0.5 ? step(0, source.x) * (1 - step(0.5, source.x))
                        : step(0.5, source.x) * step(source.x, 1);
float2 grid = max(floor(Grid.xy), 1);
float frame = clamp(floor(Frame), 0, grid.x * grid.y - 1);
float2 cell = float2(fmod(frame, grid.x), floor(frame / grid.x));
// Sample inside the cell to prevent the adjacent expression bleeding into the edge.
float2 inset = min(Texel.xy * grid * 0.5, 0.49);
float2 atlasUV = (cell + clamp(source, inset, 1 - inset)) / grid;
float4 tex = Texture2DSampleLevel(Atlas, AtlasSampler, atlasUV, 0);
return tex.rgb * Color.rgb * max(Emission, 0) * visible * AtlasVisible;
