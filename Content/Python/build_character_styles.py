import unreal

lib=unreal.EditorAssetLibrary
edit=unreal.MaterialEditingLibrary
folder='/Game/Characters/ClayRunner'
path=folder+'/M_SelectableRunner'
material=lib.load_asset(path) if lib.does_asset_exist(path) else lib.duplicate_asset(folder+'/ImportedRun/Material_0',path)
assert material
edit.delete_all_material_expressions(material)
def node(cls,x,y):
    return edit.create_material_expression(material,cls,x,y)
color=node(unreal.MaterialExpressionTextureSample,-700,-180)
color.set_editor_property('texture',lib.load_asset(folder+'/ImportedRun/Image_0'))
color.set_editor_property('sampler_type',unreal.MaterialSamplerType.SAMPLERTYPE_COLOR)
tint=node(unreal.MaterialExpressionVectorParameter,-700,20)
tint.set_editor_property('parameter_name','OutfitColor')
tint.set_editor_property('default_value',unreal.LinearColor(0.08,0.8,0.72,1))
amount=node(unreal.MaterialExpressionScalarParameter,-700,180)
amount.set_editor_property('parameter_name','StyleAmount')
amount.set_editor_property('default_value',0.0)
mix=node(unreal.MaterialExpressionCustom,-350,-150)
mix.set_editor_property('output_type',unreal.CustomMaterialOutputType.CMOT_FLOAT3)
inputs=[]
for name in ['Base','Tint','Amount']:
    entry=unreal.CustomInput()
    entry.set_editor_property('input_name',name)
    inputs.append(entry)
mix.set_editor_property('inputs',inputs)
# Select the cyan clothing while preserving the helmet, face, trousers and texture shading.
mix.set_editor_property('code','float mask = saturate((Base.g-Base.r)*6) * saturate((Base.b-Base.r)*6); return lerp(Base, Tint.rgb*max(Base.g,Base.b), mask*saturate(Amount));')
assert edit.connect_material_expressions(color,'RGB',mix,'Base')
assert edit.connect_material_expressions(tint,'RGB',mix,'Tint')
assert edit.connect_material_expressions(amount,'',mix,'Amount')
assert edit.connect_material_property(mix,'',unreal.MaterialProperty.MP_BASE_COLOR)
normal=node(unreal.MaterialExpressionTextureSample,-350,160)
normal.set_editor_property('texture',lib.load_asset(folder+'/ImportedRun/Image_2'))
normal.set_editor_property('sampler_type',unreal.MaterialSamplerType.SAMPLERTYPE_NORMAL)
assert edit.connect_material_property(normal,'RGB',unreal.MaterialProperty.MP_NORMAL)
packed=node(unreal.MaterialExpressionTextureSample,-350,380)
packed.set_editor_property('texture',lib.load_asset(folder+'/ImportedRun/Image_1'))
packed.set_editor_property('sampler_type',unreal.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR)
assert edit.connect_material_property(packed,'G',unreal.MaterialProperty.MP_ROUGHNESS)
assert edit.connect_material_property(packed,'B',unreal.MaterialProperty.MP_METALLIC)
edit.set_material_usage(material,unreal.MaterialUsage.MATUSAGE_SKELETAL_MESH)
edit.recompile_material(material)
lib.save_loaded_asset(material,only_if_is_dirty=False)
unreal.log('CR_STYLES_MATERIAL_OK')
