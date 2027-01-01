import unreal,json,struct,shutil
from pathlib import Path
root=Path(unreal.Paths.project_dir()).resolve()
source=root.parent/'Animation_Human'
lib=unreal.EditorAssetLibrary;edit=unreal.MaterialEditingLibrary;manager=unreal.InterchangeManager.get_interchange_manager_scripted()
report=[]
for ident in ['Chef','Driver','Mechanic','Pilot','Punk','Racer','Tourist','Welder']:
    folder='/Game/Characters/Humans/'+ident
    src=next(p for p in source.iterdir() if ('_'+ident+'_') in p.name)
    files={tag:next(src.rglob('*Animation_'+word+'_withSkin.glb')) for tag,word in [('Run','Running'),('Walk','Walking')]}
    local=root/'SourceAssets/Humans'/ident;local.mkdir(parents=True,exist_ok=True)
    skeleton=None;mesh=None;animations={}
    for tag,p in files.items():
        shutil.copy2(p,local/p.name)
        if lib.does_asset_exist(folder+'/SK_Human') and lib.does_asset_exist(folder+'/A_'+tag):
            mesh=lib.load_asset(folder+'/SK_Human');skeleton=mesh.get_editor_property('skeleton');animations[tag]=lib.load_asset(folder+'/A_'+tag);continue
        pipeline=unreal.InterchangeGenericAssetsPipeline();pipeline.set_editor_property('use_source_name_for_asset',False)
        pipeline.mesh_pipeline.set_editor_property('create_physics_asset',False)
        if skeleton:
            common=pipeline.common_skeletal_meshes_and_animations_properties
            common.set_editor_property('skeleton',skeleton);common.set_editor_property('import_only_animations',True)
        settings=unreal.ImportAssetParameters();settings.set_editor_property('is_automated',True)
        settings.set_editor_property('override_pipelines',[unreal.SoftObjectPath(pipeline.get_path_name())])
        destination=folder+'/Imported'+tag
        assert manager.import_asset(destination,manager.create_source_data(str(local/p.name)),settings),ident+tag
        for path in lib.list_assets(destination,recursive=True,include_folder=False):
            asset=lib.load_asset(path)
            if isinstance(asset,unreal.SkeletalMesh) and not skeleton:
                mesh=asset;skeleton=mesh.get_editor_property('skeleton');assert lib.rename_asset(path,folder+'/SK_Human')
            elif isinstance(asset,unreal.AnimSequence):
                assert lib.rename_asset(path,folder+'/A_'+tag)
                asset.set_editor_property('enable_root_motion',False);asset.set_editor_property('force_root_lock',True);animations[tag]=asset
            elif isinstance(asset,unreal.Texture):asset.set_editor_property('max_texture_size',2048)
            lib.save_loaded_asset(asset,only_if_is_dirty=False)
    assert mesh and skeleton and len(animations)==2,ident
    # Read the source material's actual texture roles: some characters have no normal map.
    data=files['Run'].read_bytes();size=struct.unpack_from('<I',data,12)[0];gltf=json.loads(data[20:20+size])
    source_material=gltf['materials'][0];pbr=source_material['pbrMetallicRoughness']
    imported=[lib.load_asset(p) for p in lib.list_assets(folder+'/ImportedRun',recursive=True,include_folder=False)]
    materials=[a for a in imported if isinstance(a,unreal.Material)]
    assert len(materials)==1,(ident,'materials',len(materials));material=materials[0];edit.delete_all_material_expressions(material)
    for row,(entry,kind) in enumerate([(pbr.get('baseColorTexture'),'Color'),(pbr.get('metallicRoughnessTexture'),'ORM'),(source_material.get('normalTexture'),'Normal')]):
        if not entry:continue
        index=gltf['textures'][entry['index']]['source'];image_name=gltf['images'][index].get('name','Image_'+str(index))
        tex=lib.load_asset(folder+'/ImportedRun/'+image_name);assert tex,(ident,index,image_name)
        tex.set_editor_property('max_texture_size',2048);tex.set_editor_property('srgb',kind=='Color')
        tex.set_editor_property('compression_settings',unreal.TextureCompressionSettings.TC_NORMALMAP if kind=='Normal' else unreal.TextureCompressionSettings.TC_DEFAULT)
        lib.save_loaded_asset(tex,only_if_is_dirty=False)
        node=edit.create_material_expression(material,unreal.MaterialExpressionTextureSample,-400,row*240);node.set_editor_property('texture',tex)
        node.set_editor_property('sampler_type',unreal.MaterialSamplerType.SAMPLERTYPE_COLOR if kind=='Color' else unreal.MaterialSamplerType.SAMPLERTYPE_NORMAL if kind=='Normal' else unreal.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR)
        for channel,prop in ([('RGB',unreal.MaterialProperty.MP_BASE_COLOR)] if kind=='Color' else [('RGB',unreal.MaterialProperty.MP_NORMAL)] if kind=='Normal' else [('G',unreal.MaterialProperty.MP_ROUGHNESS),('B',unreal.MaterialProperty.MP_METALLIC)]):assert edit.connect_material_property(node,channel,prop)
    edit.set_material_usage(material,unreal.MaterialUsage.MATUSAGE_SKELETAL_MESH);edit.recompile_material(material)
    # A faster playback of this character's run is the sprint sample; no retargeting between different bodies.
    sprint=lib.load_asset(folder+'/A_Sprint') if lib.does_asset_exist(folder+'/A_Sprint') else lib.duplicate_asset(folder+'/A_Run',folder+'/A_Sprint');assert sprint
    sprint.set_editor_property('rate_scale',1.4)
    assert unreal.FEEditorLibrary.build_locomotion_for_character(animations['Walk'],animations['Run'],sprint,mesh,folder)
    for name in ['A_Idle','BS_Locomotion']:
        a=unreal.load_object(None,folder+'/'+name+'.'+name);assert a;lib.save_loaded_asset(a,only_if_is_dirty=False)
    lib.save_directory(folder,only_if_is_dirty=False,recursive=True)
    report.append({'character':ident,'mesh':mesh.get_path_name(),'skeleton':skeleton.get_path_name(),'bounds':str(mesh.get_bounds()),'animations':['Idle','Walk','Run','Sprint']})
    unreal.log('CR_HUMAN_IMPORTED '+ident)
(root/'SourceAssets/Humans/import-report.json').write_text(json.dumps(report,indent=2),encoding='utf8')
unreal.log('CR_HUMAN_ROSTER_IMPORTED new_models='+str(len(report)))
