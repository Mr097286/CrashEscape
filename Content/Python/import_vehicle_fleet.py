import unreal,json,re
from pathlib import Path
root=Path(unreal.Paths.project_dir()).resolve();lib=unreal.EditorAssetLibrary;tools=unreal.AssetToolsHelpers.get_asset_tools();edit=unreal.MaterialEditingLibrary
unreal.SystemLibrary.execute_console_command(None,'Interchange.FeatureFlags.Import.FBX 0')
def imported(filename,folder,name,options=None):
 t=unreal.AssetImportTask();t.filename=str(filename);t.destination_path=folder;t.destination_name=name;t.automated=True;t.replace_existing=True;t.replace_existing_settings=True;t.save=True
 if options:t.options=options;t.factory=unreal.FbxFactory()
 tools.import_asset_tasks([t]);a=lib.load_asset(folder+'/'+name)
 if not a:raise RuntimeError('Import failed: '+name)
 return a
report_path=root/'SourceAssets/Vehicles/fleet-import-report.json'
reports=json.loads(report_path.read_text()) if report_path.exists() else []
selection=re.search(r'-CRImportVehicle=(\w+)',unreal.SystemLibrary.get_command_line())
names=['RocketVan','FanHover','ShieldTruck','MagnetTow']
if selection:
 assert selection[1] in names,selection[1]
 names=[selection[1]]
for name in names:
 source=root/'SourceAssets/Vehicles'/name;folder='/Game/Vehicles/'+name;meta=json.loads((source/'model.json').read_text());cache={};materials={}
 def texture(info,semantic):
  idx=meta['textures'][info['index']]['source'];key=(idx,semantic)
  if key not in cache:
   t=imported(source/'Textures'/meta['imagefiles'][idx],folder+'/Textures','T_'+name+'_'+semantic+'_'+str(idx));t.set_editor_property('srgb',semantic in ['BaseColor','Emissive']);t.set_editor_property('compression_settings',unreal.TextureCompressionSettings.TC_NORMALMAP if semantic=='Normal' else unreal.TextureCompressionSettings.TC_MASKS if semantic=='ORM' else unreal.TextureCompressionSettings.TC_DEFAULT)
   if semantic=='Normal':t.set_editor_property('flip_green_channel',True)
   lib.save_loaded_asset(t,only_if_is_dirty=False);cache[key]=t
  return cache[key]
 for i,d in enumerate(meta['materials']):
  path=folder+'/M_'+name+'_'+str(i);m=lib.load_asset(path) if lib.does_asset_exist(path) else tools.create_asset('M_'+name+'_'+str(i),folder,unreal.Material,unreal.MaterialFactoryNew());edit.delete_all_material_expressions(m)
  p=d.get('pbrMetallicRoughness',{});color=p.get('baseColorFactor',[1,1,1,1]);m.set_editor_property('two_sided',d.get('doubleSided',True))
  if d.get('alphaMode')=='BLEND':m.set_editor_property('blend_mode',unreal.BlendMode.BLEND_TRANSLUCENT);m.set_editor_property('translucency_lighting_mode',unreal.TranslucencyLightingMode.TLM_SURFACE)
  def scalar(v,prop):
   n=edit.create_material_expression(m,unreal.MaterialExpressionConstant);n.set_editor_property('r',v);assert edit.connect_material_property(n,'',prop)
  def vector(c,prop):
   n=edit.create_material_expression(m,unreal.MaterialExpressionConstant3Vector);n.set_editor_property('constant',unreal.LinearColor(c[0],c[1],c[2],1));assert edit.connect_material_property(n,'',prop);return n
  def sample(info,semantic):
   n=edit.create_material_expression(m,unreal.MaterialExpressionTextureSample);n.texture=texture(info,semantic);n.sampler_type=unreal.MaterialSamplerType.SAMPLERTYPE_NORMAL if semantic=='Normal' else unreal.MaterialSamplerType.SAMPLERTYPE_MASKS if semantic=='ORM' else unreal.MaterialSamplerType.SAMPLERTYPE_COLOR;return n
  base=sample(p['baseColorTexture'],'BaseColor') if 'baseColorTexture' in p else vector(color,unreal.MaterialProperty.MP_BASE_COLOR)
  bright=edit.create_material_expression(m,unreal.MaterialExpressionScalarParameter);bright.set_editor_property('parameter_name','Brightness');bright.set_editor_property('default_value',1)
  mul=edit.create_material_expression(m,unreal.MaterialExpressionMultiply);edit.connect_material_expressions(base,'RGB' if 'baseColorTexture' in p else '',mul,'A');edit.connect_material_expressions(bright,'',mul,'B');edit.connect_material_property(mul,'',unreal.MaterialProperty.MP_BASE_COLOR)
  if 'metallicRoughnessTexture' in p:
   n=sample(p['metallicRoughnessTexture'],'ORM');edit.connect_material_property(n,'G',unreal.MaterialProperty.MP_ROUGHNESS);edit.connect_material_property(n,'B',unreal.MaterialProperty.MP_METALLIC)
  else:scalar(p.get('roughnessFactor',1),unreal.MaterialProperty.MP_ROUGHNESS);scalar(p.get('metallicFactor',1),unreal.MaterialProperty.MP_METALLIC)
  if 'normalTexture' in d:edit.connect_material_property(sample(d['normalTexture'],'Normal'),'RGB',unreal.MaterialProperty.MP_NORMAL)
  if 'emissiveTexture' in d:edit.connect_material_property(sample(d['emissiveTexture'],'Emissive'),'RGB',unreal.MaterialProperty.MP_EMISSIVE_COLOR)
  elif any(d.get('emissiveFactor',[0,0,0])):vector(d['emissiveFactor'],unreal.MaterialProperty.MP_EMISSIVE_COLOR)
  if d.get('alphaMode')=='BLEND':scalar(color[3],unreal.MaterialProperty.MP_OPACITY)
  edit.layout_material_expressions(m);edit.recompile_material(m);lib.save_loaded_asset(m,only_if_is_dirty=False);materials[d['slot']]=m
 opt=unreal.FbxImportUI();opt.import_mesh=True;opt.import_as_skeletal=False;opt.mesh_type_to_import=unreal.FBXImportType.FBXIT_STATIC_MESH;opt.automated_import_should_detect_type=False;opt.import_materials=False;opt.import_textures=False
 data=opt.static_mesh_import_data;data.combine_meshes=True;data.auto_generate_collision=False;data.generate_lightmap_u_vs=False;data.transform_vertex_to_absolute=True;data.normal_import_method=unreal.FBXNormalImportMethod.FBXNIM_IMPORT_NORMALS_AND_TANGENTS;data.import_rotation=unreal.Rotator(pitch=0,yaw=180,roll=0)
 if lib.does_asset_exist(folder+'/SM_'+name):lib.delete_asset(folder+'/SM_'+name)
 mesh=imported(source/('SM_'+name+'.fbx'),folder,'SM_'+name,opt)
 slots=mesh.get_editor_property('static_materials')
 for i,slot in enumerate(slots):
  key=str(slot.get_editor_property('material_slot_name'))
  assert key in materials,(name,key,list(materials));mesh.set_material(i,materials[key])
 sub=unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem) or unreal.StaticMeshEditorSubsystem();sub.remove_collisions(mesh);sub.add_simple_collisions(mesh,unreal.ScriptingCollisionShapeType.NDOP26)
 mesh.get_editor_property('body_setup').set_editor_property('collision_trace_flag',unreal.CollisionTraceFlag.CTF_USE_SIMPLE_AS_COMPLEX)
 b=mesh.get_bounds();size=[b.box_extent.x*2,b.box_extent.y*2,b.box_extent.z*2]
 assert all(abs(a-v)<.2 for a,v in zip(size,meta['size_cm'])),(name,size,meta['size_cm'])
 assert abs(b.origin.z-b.box_extent.z-meta['bottom_cm'])<.2
 lib.save_loaded_asset(mesh,only_if_is_dirty=False);lib.save_directory(folder,only_if_is_dirty=False,recursive=True)
 report={'name':name,'asset':mesh.get_path_name(),'triangles':meta['triangles'],'size_cm':size,'bottom_cm':b.origin.z-b.box_extent.z,'materials':len(slots)};reports=[r for r in reports if r['name']!=name];reports.append(report);unreal.log('CR_FLEET_IMPORTED '+str(report))
(root/'SourceAssets/Vehicles/fleet-import-report.json').write_text(json.dumps(reports,indent=2));unreal.log('CR_FLEET_IMPORT_OK')
