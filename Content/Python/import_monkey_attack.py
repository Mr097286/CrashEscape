import unreal
from pathlib import Path
root=Path(unreal.Paths.project_dir()).resolve();lib=unreal.EditorAssetLibrary
mesh=lib.load_asset('/Game/Characters/ManiacMonkey/SK_Monkey');assert mesh
pipeline=unreal.InterchangeGenericAssetsPipeline();pipeline.set_editor_property('use_source_name_for_asset',False)
pipeline.mesh_pipeline.set_editor_property('create_physics_asset',False)
common=pipeline.common_skeletal_meshes_and_animations_properties
common.set_editor_property('skeleton',mesh.get_editor_property('skeleton'));common.set_editor_property('import_only_animations',True)
settings=unreal.ImportAssetParameters();settings.set_editor_property('is_automated',True);settings.set_editor_property('override_pipelines',[unreal.SoftObjectPath(pipeline.get_path_name())])
manager=unreal.InterchangeManager.get_interchange_manager_scripted();dest='/Game/Characters/ManiacMonkey/ImportedAttack'
assert manager.import_asset(dest,manager.create_source_data(str(root/'SourceAssets/Monkeys/Maniac/ManiacMonkey_Attack.glb')),settings)
clips=[]
for p in lib.list_assets(dest,recursive=True,include_folder=False):
 a=lib.load_asset(p)
 if isinstance(a,unreal.AnimSequence):
  target='/Game/Characters/ManiacMonkey/A_Attack'
  if lib.does_asset_exist(target):lib.delete_asset(target)
  assert lib.rename_asset(p,target)
  a.set_editor_property('enable_root_motion',False);a.set_editor_property('force_root_lock',True);lib.save_loaded_asset(a,only_if_is_dirty=False);clips.append(a.get_path_name())
assert len(clips)==1,clips
unreal.log('CR_ATTACK_IMPORTED '+str(clips))
