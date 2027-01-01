import unreal
from pathlib import Path

root=Path(unreal.Paths.project_dir()).resolve()
source=root/'SourceAssets'/'Character'
folder='/Game/Characters/ClayRunner'
tools=unreal.AssetToolsHelpers.get_asset_tools()
library=unreal.EditorAssetLibrary
manager=unreal.InterchangeManager.get_interchange_manager_scripted()
skeleton=None
animations={}
for tag, filename in [('Run','Meshy_AI_biped_Animation_Running_withSkin.glb'),('Walk','Meshy_AI_biped_Animation_Walking_withSkin.glb'),('Sprint','Meshy_AI_biped_Animation_run_fast_10_withSkin.glb')]:
    pipeline=unreal.InterchangeGenericAssetsPipeline()
    pipeline.set_editor_property('use_source_name_for_asset',False)
    pipeline.mesh_pipeline.set_editor_property('create_physics_asset',False)
    if skeleton:
        common=pipeline.common_skeletal_meshes_and_animations_properties
        common.set_editor_property('skeleton',skeleton)
        common.set_editor_property('import_only_animations',True)
    settings=unreal.ImportAssetParameters()
    settings.set_editor_property('is_automated',True)
    settings.set_editor_property('override_pipelines',[unreal.SoftObjectPath(pipeline.get_path_name())])
    data=manager.create_source_data(str(source/filename))
    destination=folder+'/Imported'+tag
    if not manager.import_asset(destination,data,settings):
        raise RuntimeError('Import failed: '+tag)
    for path in library.list_assets(destination,recursive=True,include_folder=False):
        asset=library.load_asset(path)
        if isinstance(asset,unreal.SkeletalMesh) and not skeleton:
            skeleton=asset.get_editor_property('skeleton')
            if not library.rename_asset(path,folder+'/SK_ClayRunner'):
                raise RuntimeError('Cannot name character mesh')
            unreal.log('CR_CHARACTER_MESH '+str(asset.get_bounds()))
        elif isinstance(asset,unreal.AnimSequence):
            target=folder+'/A_'+tag
            if not library.rename_asset(path,target):raise RuntimeError('Cannot name animation '+tag)
            asset.set_editor_property('enable_root_motion',False)
            asset.set_editor_property('force_root_lock',True)
            animations[tag]=asset
        elif isinstance(asset,unreal.Texture):
            asset.set_editor_property('max_texture_size',2048)
        library.save_loaded_asset(asset)
    if tag=='Run' and not skeleton:raise RuntimeError('No skeleton imported')
if not unreal.FEEditorLibrary.build_character_locomotion(animations['Walk'],animations['Run'],animations['Sprint']):
    raise RuntimeError('Locomotion creation failed')
for name in ['A_Idle','BS_Locomotion']:
    asset=unreal.load_object(None,folder+'/'+name+'.'+name)
    if not asset:raise RuntimeError('Missing '+name)
    library.save_loaded_asset(asset,only_if_is_dirty=False)
library.save_directory(folder,only_if_is_dirty=False,recursive=True)
exec((Path(__file__).with_name('fix_runner_material.py')).read_text(encoding='utf-8'))
unreal.log('CR_CHARACTER_IMPORT_OK skeletal mesh, textures, idle/walk/run/sprint blend')
