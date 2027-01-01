import unreal,json
from pathlib import Path
root=Path(unreal.Paths.project_dir()).resolve()
source=root/'SourceAssets'/'Vehicles'/'UserJumpKart'
meta=json.loads((source/'parts.json').read_text(encoding='utf-8'))
folder='/Game/Vehicles/UserJumpKart'
lib=unreal.EditorAssetLibrary;tools=unreal.AssetToolsHelpers.get_asset_tools();editing=unreal.MaterialEditingLibrary
unreal.SystemLibrary.execute_console_command(None,'Interchange.FeatureFlags.Import.FBX 0')
def import_task(filename,dest,name,options=None):
    task=unreal.AssetImportTask();task.set_editor_property('filename',str(filename));task.set_editor_property('destination_path',dest);task.set_editor_property('destination_name',name)
    task.set_editor_property('automated',True);task.set_editor_property('replace_existing',True);task.set_editor_property('save',True)
    task.set_editor_property('replace_existing_settings',True)
    if options:
        task.set_editor_property('options',options);task.set_editor_property('factory',unreal.FbxFactory())
    tools.import_asset_tasks([task])
    asset=lib.load_asset(dest+'/'+name)
    if not asset:raise RuntimeError('Missing import '+dest+'/'+name+'; '+str(task.get_editor_property('imported_object_paths')))
    return asset
textures={}
for suffix in ['Color','ORM']:
    tex=import_task(source/'Textures'/('T_UserKart_'+suffix+'.png'),folder+'/Textures','T_UserKart_'+suffix)
    tex.set_editor_property('srgb',suffix=='Color');tex.set_editor_property('max_texture_size',2048)
    if suffix=='ORM':tex.set_editor_property('compression_settings',unreal.TextureCompressionSettings.TC_MASKS)
    lib.save_loaded_asset(tex,only_if_is_dirty=False);textures[suffix]=tex
def mat(name):
    result=lib.load_asset(folder+'/'+name)
    if not result:result=tools.create_asset(name,folder,unreal.Material,unreal.MaterialFactoryNew())
    editing.delete_all_material_expressions(result);return result
base=mat('M_UserKart')
for suffix,y in [('Color',0),('ORM',250)]:
    node=editing.create_material_expression(base,unreal.MaterialExpressionTextureSample,-400,y);node.set_editor_property('texture',textures[suffix])
    node.set_editor_property('sampler_type',unreal.MaterialSamplerType.SAMPLERTYPE_COLOR if suffix=='Color' else unreal.MaterialSamplerType.SAMPLERTYPE_MASKS)
    for channel,prop in ([('RGB',unreal.MaterialProperty.MP_BASE_COLOR)] if suffix=='Color' else [('G',unreal.MaterialProperty.MP_ROUGHNESS),('B',unreal.MaterialProperty.MP_METALLIC)]):
        assert editing.connect_material_property(node,channel,prop)
cap=mat('M_CutInterior')
node=editing.create_material_expression(cap,unreal.MaterialExpressionConstant3Vector,-300,0);node.set_editor_property('constant',unreal.LinearColor(.025,.042,.055,1));editing.connect_material_property(node,'',unreal.MaterialProperty.MP_BASE_COLOR)
rough=editing.create_material_expression(cap,unreal.MaterialExpressionConstant,-300,160);rough.set_editor_property('r',.7);editing.connect_material_property(rough,'',unreal.MaterialProperty.MP_ROUGHNESS)
for material in [base,cap]:editing.recompile_material(material);lib.save_loaded_asset(material,only_if_is_dirty=False)
sub=unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem) or unreal.StaticMeshEditorSubsystem()
results=[]
for part in meta['parts']:
    name=part['name']
    opt=unreal.FbxImportUI();opt.set_editor_property('import_mesh',True);opt.set_editor_property('import_as_skeletal',False);opt.set_editor_property('mesh_type_to_import',unreal.FBXImportType.FBXIT_STATIC_MESH)
    opt.set_editor_property('automated_import_should_detect_type',False);opt.set_editor_property('import_materials',False);opt.set_editor_property('import_textures',False)
    data=opt.static_mesh_import_data;data.set_editor_property('combine_meshes',True);data.set_editor_property('auto_generate_collision',False)
    data.set_editor_property('import_uniform_scale',1.0)
    data.set_editor_property('generate_lightmap_u_vs',False);data.set_editor_property('transform_vertex_to_absolute',True)
    data.set_editor_property('normal_import_method',unreal.FBXNormalImportMethod.FBXNIM_IMPORT_NORMALS_AND_TANGENTS)
    # This folder is generated solely by this importer; replace early prototype imports with corrected unit metadata.
    if lib.does_asset_exist(folder+'/Parts/'+name):lib.delete_asset(folder+'/Parts/'+name)
    mesh=import_task(source/'Parts'/(name+'.fbx'),folder+'/Parts',name,opt)
    bounds=mesh.get_bounds()
    target_extent=(part['bounds_m'][1][0]-part['bounds_m'][0][0])*50
    factor=target_extent/bounds.box_extent.x
    assert abs(factor-1)<.001,(name,'source units',factor)
    for i,slot in enumerate(mesh.get_editor_property('static_materials')):
        mesh.set_material(i,cap if 'CutInterior' in str(slot.material_slot_name) else base)
    sub.remove_collisions(mesh)
    shape=unreal.ScriptingCollisionShapeType.SPHERE if 'Wheel_' in name else unreal.ScriptingCollisionShapeType.NDOP26
    assert sub.add_simple_collisions(mesh,shape)>=0,name+' collision failed'
    mesh.get_editor_property('body_setup').set_editor_property('collision_trace_flag',unreal.CollisionTraceFlag.CTF_USE_SIMPLE_AS_COMPLEX)
    lib.save_loaded_asset(mesh,only_if_is_dirty=False)
    bounds=mesh.get_bounds();results.append({'name':name,'origin':[bounds.origin.x,bounds.origin.y,bounds.origin.z],'extent':[bounds.box_extent.x,bounds.box_extent.y,bounds.box_extent.z],'simple_collisions':sub.get_simple_collision_count(mesh),'convex_collisions':sub.get_convex_collision_count(mesh)})
    unreal.log('CR_KART_PART '+name+' '+str(bounds))
lib.save_directory(folder,only_if_is_dirty=False,recursive=True)
(source/'ue-import-report.json').write_text(json.dumps(results,indent=2),encoding='utf-8')
unreal.log('CR_USER_KART_IMPORT_OK parts='+str(len(results)))
