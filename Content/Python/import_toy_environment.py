import unreal,json
from pathlib import Path
root=Path(unreal.Paths.project_dir()).resolve();src=root/'SourceAssets/Environment/Toy'
lib=unreal.EditorAssetLibrary;tools=unreal.AssetToolsHelpers.get_asset_tools();edit=unreal.MaterialEditingLibrary
sub=unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem) or unreal.StaticMeshEditorSubsystem()
unreal.SystemLibrary.execute_console_command(None,'Interchange.FeatureFlags.Import.FBX 0')
folder='/Game/Environment/Toy';materials={};report=[]
for row in json.loads((src/'assets.json').read_text()):
    for name,values in row['materials'].items():
        if name in materials:continue
        m=lib.load_asset(folder+'/Materials/M_'+name) if lib.does_asset_exist(folder+'/Materials/M_'+name) else tools.create_asset('M_'+name,folder+'/Materials',unreal.Material,unreal.MaterialFactoryNew())
        edit.delete_all_material_expressions(m)
        n=edit.create_material_expression(m,unreal.MaterialExpressionConstant3Vector);n.set_editor_property('constant',unreal.LinearColor(*values['color']));edit.connect_material_property(n,'',unreal.MaterialProperty.MP_BASE_COLOR)
        for value,prop in [(values['roughness'],unreal.MaterialProperty.MP_ROUGHNESS),(values['metallic'],unreal.MaterialProperty.MP_METALLIC)]:
            n=edit.create_material_expression(m,unreal.MaterialExpressionConstant);n.set_editor_property('r',value);edit.connect_material_property(n,'',prop)
        edit.set_material_usage(m,unreal.MaterialUsage.MATUSAGE_INSTANCED_STATIC_MESHES);edit.recompile_material(m);lib.save_loaded_asset(m);materials[name]=m
    name=row['name'];dest='SM_'+name
    opt=unreal.FbxImportUI();opt.import_mesh=True;opt.import_as_skeletal=False;opt.mesh_type_to_import=unreal.FBXImportType.FBXIT_STATIC_MESH;opt.automated_import_should_detect_type=False;opt.import_materials=False;opt.import_textures=False
    imp=opt.static_mesh_import_data;imp.combine_meshes=True;imp.auto_generate_collision=False;imp.one_convex_hull_per_ucx=True;imp.generate_lightmap_u_vs=False;imp.transform_vertex_to_absolute=True;imp.normal_import_method=unreal.FBXNormalImportMethod.FBXNIM_IMPORT_NORMALS_AND_TANGENTS
    task=unreal.AssetImportTask();task.filename=str(src/(name+'.fbx'));task.destination_path=folder+'/Meshes';task.destination_name=dest;task.automated=True;task.replace_existing=True;task.options=opt;task.factory=unreal.FbxFactory();task.save=True;tools.import_asset_tasks([task])
    mesh=lib.load_asset(folder+'/Meshes/'+dest);assert mesh,name
    for i,slot in enumerate(mesh.get_editor_property('static_materials')):
        slotname=str(slot.get_editor_property('material_slot_name'));assert slotname in materials,(name,slotname);mesh.set_material(i,materials[slotname])
    hulls=sub.get_convex_collision_count(mesh)
    assert name=='P05_PuddleTile' or hulls>0,(name,'Missing custom collision')
    mesh.get_editor_property('body_setup').set_editor_property('collision_trace_flag',unreal.CollisionTraceFlag.CTF_USE_SIMPLE_AS_COMPLEX)
    settings=unreal.EditorScriptingMeshReductionOptions();settings.auto_compute_lod_screen_size=False
    settings.reduction_settings=[unreal.EditorScriptingMeshReductionSettings(percent_triangles=1.,screen_size=1.),unreal.EditorScriptingMeshReductionSettings(percent_triangles=.55,screen_size=.18),unreal.EditorScriptingMeshReductionSettings(percent_triangles=.25,screen_size=.06)]
    sub.set_lods(mesh,settings);lib.save_loaded_asset(mesh,only_if_is_dirty=False)
    b=mesh.get_bounds();assert 100<b.box_extent.z*2<1000 or name=='P05_PuddleTile',(name,b)
    report.append(dict(name=name,hulls=hulls,lods=sub.get_lod_count(mesh),triangles=row['triangles'],size_cm=[2*b.box_extent.x,2*b.box_extent.y,2*b.box_extent.z]))
task=unreal.AssetImportTask();task.filename=str(root/'SourceAssets/Audio/01_garage_dash.wav');task.destination_path='/Game/Audio/Music';task.destination_name='SW_GarageDash';task.automated=True;task.replace_existing=True;task.factory=unreal.SoundFactory();task.save=True;tools.import_asset_tasks([task])
sound=lib.load_asset('/Game/Audio/Music/SW_GarageDash');assert isinstance(sound,unreal.SoundWave)
sound.set_editor_property('looping',True);sound.set_editor_property('volume',.5);sound.set_editor_property('sound_group',unreal.SoundGroup.SOUNDGROUP_MUSIC);sound.set_editor_property('compression_quality',80)
lib.save_loaded_asset(sound,only_if_is_dirty=False)
(src/'ue-import-report.json').write_text(json.dumps(report,indent=2))
unreal.log('CR_TOY_IMPORT_OK meshes='+str(len(report))+' music='+sound.get_path_name())
