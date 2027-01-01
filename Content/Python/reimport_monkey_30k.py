import unreal,shutil,json
from pathlib import Path
root=Path(unreal.Paths.project_dir()).resolve();folder='/Game/Characters/ManiacMonkey'
local=root/'SourceAssets/Monkeys/Maniac';lib=unreal.EditorAssetLibrary
for clip in ['Running','Walking']:
    name='ManiacMonkey_'+clip+'_30k.glb';shutil.copy2(root.parent/'ManiacMonkey-Animation-Fixed'/name,local/name)
mesh=lib.load_asset(folder+'/SK_Monkey');assert mesh
materials=mesh.get_editor_property('materials');skeleton=mesh.get_editor_property('skeleton')
pipeline=unreal.InterchangeGenericAssetsPipeline();pipeline.set_editor_property('use_source_name_for_asset',False)
pipeline.mesh_pipeline.set_editor_property('create_physics_asset',False)
pipeline.common_skeletal_meshes_and_animations_properties.set_editor_property('skeleton',skeleton)
pipeline.animation_pipeline.set_editor_property('import_animations',False)
pipeline.material_pipeline.set_editor_property('import_materials',False)
pipeline.material_pipeline.texture_pipeline.set_editor_property('import_textures',False)
settings=unreal.ImportAssetParameters();settings.set_editor_property('is_automated',True);settings.set_editor_property('reimport_asset',mesh)
settings.set_editor_property('override_pipelines',[unreal.SoftObjectPath(pipeline.get_path_name())])
manager=unreal.InterchangeManager.get_interchange_manager_scripted()
assert manager.import_asset(folder,manager.create_source_data(str(local/'ManiacMonkey_Running_30k.glb')),settings)
mesh.set_editor_property('materials',materials);assert mesh.get_editor_property('skeleton')==skeleton
lib.save_loaded_asset(mesh,only_if_is_dirty=False)
sub=unreal.get_editor_subsystem(unreal.SkeletalMeshEditorSubsystem);vertices=sub.get_num_verts(mesh,0);assert 0<vertices<90000,vertices
unreal.log('CR_MONKEY_30K_REIMPORTED vertices='+str(vertices)+' mesh='+mesh.get_path_name())
