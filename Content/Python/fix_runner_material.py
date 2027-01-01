import unreal

folder='/Game/Characters/ClayRunner'
library=unreal.EditorAssetLibrary
editing=unreal.MaterialEditingLibrary
material=library.load_asset(folder+'/ImportedRun/Material_0')
assert material
editing.delete_all_material_expressions(material)
textures={name:library.load_asset(folder+'/ImportedRun/'+name) for name in ['Image_0','Image_1','Image_2']}
for name,texture in textures.items():
    assert texture
    texture.set_editor_property('max_texture_size',2048)
    texture.set_editor_property('srgb',name=='Image_0')
    texture.set_editor_property('compression_settings',unreal.TextureCompressionSettings.TC_NORMALMAP if name=='Image_2' else unreal.TextureCompressionSettings.TC_DEFAULT)
    library.save_loaded_asset(texture,only_if_is_dirty=False)

color=editing.create_material_expression(material,unreal.MaterialExpressionTextureSample,-500,-200)
color.set_editor_property('texture',textures['Image_0'])
color.set_editor_property('sampler_type',unreal.MaterialSamplerType.SAMPLERTYPE_COLOR)
assert editing.connect_material_property(color,'RGB',unreal.MaterialProperty.MP_BASE_COLOR)
normal=editing.create_material_expression(material,unreal.MaterialExpressionTextureSample,-500,60)
normal.set_editor_property('texture',textures['Image_2'])
normal.set_editor_property('sampler_type',unreal.MaterialSamplerType.SAMPLERTYPE_NORMAL)
assert editing.connect_material_property(normal,'RGB',unreal.MaterialProperty.MP_NORMAL)
packed=editing.create_material_expression(material,unreal.MaterialExpressionTextureSample,-500,300)
packed.set_editor_property('texture',textures['Image_1'])
packed.set_editor_property('sampler_type',unreal.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR)
assert editing.connect_material_property(packed,'G',unreal.MaterialProperty.MP_ROUGHNESS)
assert editing.connect_material_property(packed,'B',unreal.MaterialProperty.MP_METALLIC)
editing.set_material_usage(material,unreal.MaterialUsage.MATUSAGE_SKELETAL_MESH)
editing.recompile_material(material)
mesh=library.load_asset(folder+'/SK_ClayRunner')
library.save_loaded_asset(material,only_if_is_dirty=False)
library.save_loaded_asset(mesh,only_if_is_dirty=False)
unreal.log('CR_CHARACTER_MATERIAL_OK base color, normal and metallic/roughness textures connected')
