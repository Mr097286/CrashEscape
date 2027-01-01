import unreal,json
from pathlib import Path
root=Path(unreal.Paths.project_dir()).resolve();source=root/'SourceAssets/Vehicles/TrapPickup';folder='/Game/Vehicles/TrapPickup'
meta=json.loads((source/'model.json').read_text());lib=unreal.EditorAssetLibrary;tools=unreal.AssetToolsHelpers.get_asset_tools();editing=unreal.MaterialEditingLibrary
unreal.SystemLibrary.execute_console_command(None,'Interchange.FeatureFlags.Import.FBX 0')
def load(name):return lib.load_asset(name) if lib.does_asset_exist(name) else None
def import_asset(filename,dest,name,options=None):
 task=unreal.AssetImportTask();task.filename=str(filename);task.destination_path=dest;task.destination_name=name;task.automated=True;task.replace_existing=True;task.replace_existing_settings=True;task.save=True
 if options:task.options=options;task.factory=unreal.FbxFactory()
 tools.import_asset_tasks([task]);asset=load(dest+'/'+name)
 if not asset:raise RuntimeError('Import failed '+name+' '+str(task.imported_object_paths))
 return asset
textures={}
for key,filename,srgb,compression in [('BaseColor','BaseColor_4K.png',True,unreal.TextureCompressionSettings.TC_DEFAULT),('Normal','Normal_4K.png',False,unreal.TextureCompressionSettings.TC_NORMALMAP),('MetallicRoughness','MetallicRoughness_2K.png',False,unreal.TextureCompressionSettings.TC_MASKS),('Emissive','Emissive_2K.png',True,unreal.TextureCompressionSettings.TC_DEFAULT)]:
 tex=import_asset(source/'Textures'/filename,folder+'/Textures','T_TrapPickup_'+key);tex.set_editor_property('srgb',srgb);tex.set_editor_property('compression_settings',compression)
 if key=='Normal':tex.set_editor_property('flip_green_channel',True)
 lib.save_loaded_asset(tex,only_if_is_dirty=False);textures[key]=tex
material=load(folder+'/M_TrapPickup') or tools.create_asset('M_TrapPickup',folder,unreal.Material,unreal.MaterialFactoryNew())
editing.delete_all_material_expressions(material)
for key,y in [('BaseColor',0),('Normal',200),('MetallicRoughness',400),('Emissive',600)]:
 node=editing.create_material_expression(material,unreal.MaterialExpressionTextureSample,-650,y);node.texture=textures[key]
 node.sampler_type=unreal.MaterialSamplerType.SAMPLERTYPE_NORMAL if key=='Normal' else unreal.MaterialSamplerType.SAMPLERTYPE_MASKS if key=='MetallicRoughness' else unreal.MaterialSamplerType.SAMPLERTYPE_COLOR
 if key=='BaseColor':
  brightness=editing.create_material_expression(material,unreal.MaterialExpressionScalarParameter,-650,-150);brightness.set_editor_property('parameter_name','Brightness');brightness.set_editor_property('default_value',1)
  multiply=editing.create_material_expression(material,unreal.MaterialExpressionMultiply,-300,0)
  assert editing.connect_material_expressions(node,'RGB',multiply,'A');assert editing.connect_material_expressions(brightness,'',multiply,'B');assert editing.connect_material_property(multiply,'',unreal.MaterialProperty.MP_BASE_COLOR)
 else:
  for channel,prop in {'Normal':[('RGB',unreal.MaterialProperty.MP_NORMAL)],'MetallicRoughness':[('G',unreal.MaterialProperty.MP_ROUGHNESS),('B',unreal.MaterialProperty.MP_METALLIC)],'Emissive':[('RGB',unreal.MaterialProperty.MP_EMISSIVE_COLOR)]}[key]:assert editing.connect_material_property(node,channel,prop)
editing.recompile_material(material);lib.save_loaded_asset(material,only_if_is_dirty=False)
opt=unreal.FbxImportUI();opt.import_mesh=True;opt.import_as_skeletal=False;opt.mesh_type_to_import=unreal.FBXImportType.FBXIT_STATIC_MESH;opt.automated_import_should_detect_type=False;opt.import_materials=False;opt.import_textures=False
data=opt.static_mesh_import_data;data.combine_meshes=True;data.auto_generate_collision=False;data.import_uniform_scale=1;data.generate_lightmap_u_vs=False;data.transform_vertex_to_absolute=True;data.normal_import_method=unreal.FBXNormalImportMethod.FBXNIM_IMPORT_NORMALS_AND_TANGENTS
data.import_rotation=unreal.Rotator(pitch=0,yaw=180,roll=0)
if lib.does_asset_exist(folder+'/SM_TrapPickup'):lib.delete_asset(folder+'/SM_TrapPickup')
mesh=import_asset(source/'SM_TrapPickup.fbx',folder,'SM_TrapPickup',opt);mesh.set_material(0,material)
sub=unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem) or unreal.StaticMeshEditorSubsystem();sub.remove_collisions(mesh);assert sub.add_simple_collisions(mesh,unreal.ScriptingCollisionShapeType.NDOP26)>=0
mesh.get_editor_property('body_setup').set_editor_property('collision_trace_flag',unreal.CollisionTraceFlag.CTF_USE_SIMPLE_AS_COMPLEX)
b=mesh.get_bounds();actual=[b.box_extent.x*2,b.box_extent.y*2,b.box_extent.z*2]
assert all(abs(a-e)<.2 for a,e in zip(actual,meta['size_cm'])),(actual,meta['size_cm'])
assert abs(b.origin.z-b.box_extent.z+75)<.1,str(b)
lib.save_loaded_asset(mesh,only_if_is_dirty=False);lib.save_directory(folder,only_if_is_dirty=False,recursive=True)
report={'asset':mesh.get_path_name(),'size_cm':actual,'bottom_cm':b.origin.z-b.box_extent.z,'source_triangles':meta['triangles'],'material':material.get_path_name(),'textures':[t.get_path_name() for t in textures.values()],'simple_collision_elements':sub.get_simple_collision_count(mesh)+sub.get_convex_collision_count(mesh)}
(source/'ue-import-report.json').write_text(json.dumps(report,indent=2));unreal.log('CR_TRAP_PICKUP_IMPORT_OK '+str(report))
