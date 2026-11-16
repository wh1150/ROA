"""Build two low-poly beveled energy shards with centered pivots (Unreal Python)."""

import unreal

ROOT = '/Game/Ter/VFX/Combat/PlayerShield/'
SHAPES = {
    'SM_TerShieldChip_Splinter': ([(-1.42, -.45), (-.63, -1.02), (.49, -.72),
                                   (1.62, .16), (.87, .69), (.32, .79), (-.53, .58)], .19),
    'SM_TerShieldChip_Flake': ([(-.89, -.08), (-.32, -.64), (.52, -.41),
                               (.82, .27), (-.12, .66)], .12),
}


def build_material():
    path = ROOT+'Materials/M_TerPlayerShield_MeshChip'
    if unreal.EditorAssetLibrary.does_asset_exist(path):
        return unreal.load_asset(path)
    asset_tools = unreal.AssetToolsHelpers.get_asset_tools()
    mat = asset_tools.create_asset('M_TerPlayerShield_MeshChip', ROOT+'Materials', unreal.Material, unreal.MaterialFactoryNew())
    mat.set_editor_property('blend_mode', unreal.BlendMode.BLEND_TRANSLUCENT)
    mat.set_editor_property('shading_model', unreal.MaterialShadingModel.MSM_UNLIT)
    mat.set_editor_property('used_with_niagara_mesh_particles', True)
    lib = unreal.MaterialEditingLibrary
    def make(cls,x,y): return lib.create_material_expression(mat,cls,x,y)
    def wire(a,out,b,pin): assert lib.connect_material_expressions(a,out,b,pin)
    color = make(unreal.MaterialExpressionParticleColor,-780,0)
    vertex = make(unreal.MaterialExpressionVertexColor,-780,220)
    tint = make(unreal.MaterialExpressionVectorParameter,-780,420)
    tint.set_editor_property('parameter_name','ChipTint')
    tint.set_editor_property('default_value',unreal.LinearColor(.40,.72,1.0,1))
    face = make(unreal.MaterialExpressionMultiply,-530,120)
    wire(vertex,'',face,'A'); wire(tint,'',face,'B')
    light = make(unreal.MaterialExpressionMultiply,-280,0)
    wire(face,'',light,'A'); wire(color,'RGB',light,'B')
    alpha = make(unreal.MaterialExpressionMultiply,-280,300)
    alpha.set_editor_property('const_b',.82)
    wire(color,'A',alpha,'A')
    glow = make(unreal.MaterialExpressionMultiply,-30,0)
    glow.set_editor_property('const_b',2.3)
    wire(light,'',glow,'A')
    assert lib.connect_material_property(glow,'',unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    assert lib.connect_material_property(alpha,'',unreal.MaterialProperty.MP_OPACITY)
    lib.recompile_material(mat)
    assert unreal.EditorAssetLibrary.save_loaded_asset(mat,False)
    return mat


def build_mesh(name, profile, thickness, material):
    path = ROOT+'Meshes/'+name
    if unreal.EditorAssetLibrary.does_asset_exist(path):
        return unreal.load_asset(path)
    cx = sum(x for x,y in profile)/len(profile)
    cy = sum(y for x,y in profile)/len(profile)
    profile = [(x-cx,y-cy) for x,y in profile]
    # Four rings: flat faces, beveled shoulders and a real side wall.
    rings = [[unreal.Vector(x*s,y*s,z*thickness) for x,y in profile]
             for s,z in [(0.89,-.50),(1.,-.27),(1.,.27),(0.89,.50)]]
    vertices, triangles, normals, colors, uv = [],[],[],[],[]
    def face(points, intensity, side=False):
        start = len(vertices)
        cross = unreal.MathLibrary.cross_vector_vector(points[1]-points[0],points[2]-points[0])
        n = cross * (1.0/cross.length())
        vertices.extend(points)
        normals.extend([n]*len(points))
        colors.extend([unreal.LinearColor(intensity,intensity,intensity,1)]*len(points))
        uv.extend([unreal.Vector2D(x,y) for x,y in ((0,0),(1,0),(1,1),(0,1))] if side
                  else [unreal.Vector2D(.5+p.x/4,.5+p.y/4) for p in points])
        triangles.extend(unreal.IntVector(start,start+i,start+i+1) for i in range(1,len(points)-1))
    face(rings[0][::-1],.54)
    face(rings[-1],.54)
    for k in range(3):
        for i in range(len(profile)):
            j = (i+1)%len(profile)
            face([rings[k][i],rings[k][j],rings[k+1][j],rings[k+1][i]], 1. if k != 1 else .71,True)
    buf = unreal.GeometryScriptSimpleMeshBuffers()
    for key,val in dict(vertices=vertices,triangles=triangles,normals=normals,vertex_colors=colors,uv0=uv).items():
        buf.set_editor_property(key,val)
    dynamic = unreal.DynamicMesh()
    unreal.GeometryScript_MeshEdits.append_buffers_to_mesh(dynamic,buf)
    opt = unreal.GeometryScriptCreateNewStaticMeshAssetOptions()
    opt.set_editor_property('enable_collision',False)
    mesh, result = unreal.GeometryScript_NewAssetUtils.create_new_static_mesh_asset_from_mesh(dynamic,path,opt)
    assert mesh, (name,result)
    mesh.set_material(0,material)
    assert unreal.EditorAssetLibrary.save_loaded_asset(mesh,False)
    print('CHIP_GEOMETRY',mesh.get_path_name(),len(triangles),mesh.get_bounds())
    return mesh


def build():
    mat = build_material()
    return [build_mesh(name,points,depth,mat) for name,(points,depth) in SHAPES.items()]


if __name__ == '__main__':
    build()
