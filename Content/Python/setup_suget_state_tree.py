"""Build and save the Suget behavior definition; leave Blueprint and map overrides intact."""
import unreal

tree = unreal.TerSugetStateTreeComponent.create_default_definition()
assert tree, 'Suget StateTree compilation failed; inspect Output Log.'
assert unreal.EditorAssetLibrary.save_loaded_asset(tree), 'Unable to save ST_Suget.'
print('SUGET_STATE_TREE_CREATED', tree.get_path_name())
