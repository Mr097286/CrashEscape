import unreal,json
from pathlib import Path
root=Path(unreal.Paths.project_dir()).resolve();source=root/'SourceAssets/Vehicles/UserJumpKartRefined';folder='/Game/Vehicles/UserJumpKartRefined/Parts'
lib=unreal.EditorAssetLibrary;tools=unreal.AssetToolsHelpers.get_asset_tools();sub=unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem) or unreal.StaticMeshEditorSubsystem()
unreal.SystemLibrary.execute_console_command(None,'Interchange.FeatureFlags.Import.FBX 0')
for part in json.loads((source/'parts.json').read_text())['parts']:
 name=part['name'];old=lib.load_asset(folder+'/'+name);assert old
 materials=[s.material_interface for s in old.static_materials];bounds=old.get_bounds()
 opt=unreal.FbxImportUI();opt.import_mesh=True;opt.import_as_skeletal=False;opt.automated_import_should_detect_type=False;opt.mesh_type_to_import=unreal.FBXImportType.FBXIT_STATIC_MESH;opt.import_materials=False;opt.import_textures=False
 data=opt.static_mesh_import_data;data.combine_meshes=True;data.auto_generate_collision=False;data.generate_lightmap_u_vs=False;data.transform_vertex_to_absolute=True;data.normal_import_method=unreal.FBXNormalImportMethod.FBXNIM_IMPORT_NORMALS_AND_TANGENTS
 t=unreal.AssetImportTask();t.filename=str(source/'Parts'/(name+'.fbx'));t.destination_path=folder;t.destination_name=name;t.automated=True;t.replace_existing=True;t.replace_existing_settings=True;t.options=opt;t.factory=unreal.FbxFactory();t.save=True;tools.import_asset_tasks([t])
 mesh=lib.load_asset(folder+'/'+name);after=mesh.get_bounds();assert (after.box_extent-bounds.box_extent).length()<.01,name
 for i,m in enumerate(materials):mesh.set_material(i,m)
 sub.remove_collisions(mesh);assert sub.add_simple_collisions(mesh,unreal.ScriptingCollisionShapeType.NDOP26)>=0
 mesh.get_editor_property('body_setup').set_editor_property('collision_trace_flag',unreal.CollisionTraceFlag.CTF_USE_SIMPLE_AS_COMPLEX);lib.save_loaded_asset(mesh,only_if_is_dirty=False)
unreal.log('CR_KART_SHADING_IMPORT_OK')
