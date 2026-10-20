"""The source coordinate node has V tiling 1; do not halve its height twice."""
import unreal
E=unreal.MaterialEditingLibrary;m=unreal.load_asset('/Game/Ter/VFX/Combat/Shield/Materials/M_TerShield')
scope=next(x for x in unreal.ObjectIterator(unreal.MaterialExpressionCustom) if x.get_outer()==m and x.get_editor_property('desc')=='Shield event visibility: local impact or full restoration')
code=scope.get_editor_property('code')
scope.set_editor_property('code',code.replace('UV.y*.5','UV.y'))
E.recompile_material(m)
assert unreal.EditorAssetLibrary.save_loaded_asset(m,only_if_is_dirty=False)
