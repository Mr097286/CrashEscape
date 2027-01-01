"""Unlit arena sky with a sunset gradient and layered low-poly cloud silhouettes."""

import unreal


SKY_PATH = "/Game/Environment/BowlConcept/Scenery/M_ConceptSkyClouds"

# The sky is expressed in angles so clouds are stable when the camera moves.
# Three cloud bands at different elevations blend polygonal, overlapping puffs.
SKY_SHADER = r"""
float3 d = normalize(-ViewDirection);
float azimuth = atan2(d.x, d.y);
float elevation = atan2(d.z, max(length(d.xy), 0.001));
float height = saturate((elevation + 0.14) * 2.4);
float3 west = normalize(float3(-0.63, 0.75, 0.10));
float warmth = pow(saturate(dot(west, d)), 5.5);
float3 horizon = lerp(float3(0.40, 0.51, 0.70), float3(0.92, 0.59, 0.37), warmth * 0.72);
float3 zenith = float3(0.085, 0.235, 0.59);
float3 sky = lerp(horizon, zenith, smoothstep(0.0, 1.0, height));
float3 glow = float3(0.54, 0.30, 0.10) * pow(saturate(dot(west, d)), 22.0);
sky += glow * (1.0 - smoothstep(0.25, 0.75, elevation));

for (int layer = 0; layer < 3; ++layer)
{
    float spacing = 0.25 + 0.09 * layer;
    float cloudLine = -0.065 + 0.111 * layer;
    float cellCount = floor(6.28318530718 / spacing + 0.5);
    float coordinate = azimuth * cellCount / 6.28318530718 + 0.34 * layer;
    float baseCell = floor(coordinate);
    // Lobes extend across cell borders. Evaluate both neighbours instead of
    // cutting a cloud at frac(coordinate)==0, and wrap the azimuth seam too.
    [unroll] for (int neighbour = -1; neighbour <= 1; ++neighbour)
    {
    float cell = baseCell + neighbour;
    float periodicCell = cell - floor(cell / cellCount) * cellCount;
    float seed = frac(sin(periodicCell * 127.1 + layer * 311.7) * 43758.54);
    float x = (coordinate - cell - 0.5) / (0.38 + 0.11 * seed);
    float y = (elevation - cloudLine - (seed - 0.5) * 0.072) / (0.022 + layer * 0.009);
    float r0 = abs(x + y * 0.16) * 0.76 + abs(y + 0.13) * 0.88;
    float r1 = abs((x - 0.18) + y * 0.14) * 0.96 + abs(y - 0.37) * 0.86;
    float r2 = abs((x + 0.41) - y * 0.21) * 1.3 + abs(y + 0.17) * 1.04;
    float edge = min(r0, min(r1, r2));
    float mask = (1.0 - smoothstep(0.70, 0.99, edge)) * (0.52 + 0.39 * seed);
    float light = smoothstep(-0.70, 0.77, y + x * -0.20);
    float3 shadow = lerp(float3(0.50, 0.48, 0.65), float3(0.75, 0.48, 0.43), warmth);
    float3 sunlit = lerp(float3(0.85, 0.81, 0.82), float3(1.0, 0.75, 0.49), warmth);
    sky = lerp(sky, lerp(shadow, sunlit, light), mask);
    }
}
return lerp(float3(0.06, 0.07, 0.10), sky, smoothstep(-0.28, -0.11, elevation));
"""


def build_sky_material(force_update=False):
    library = unreal.EditorAssetLibrary
    if library.does_asset_exist(SKY_PATH):
        material = library.load_asset(SKY_PATH)
        if force_update:
            edit = unreal.MaterialEditingLibrary
            clouds = edit.get_material_property_input_node(material, unreal.MaterialProperty.MP_EMISSIVE_COLOR)
            if not isinstance(clouds, unreal.MaterialExpressionCustom):
                raise RuntimeError('Unexpected sky material graph')
            clouds.set_editor_property('code', SKY_SHADER)
            edit.recompile_material(material)
            if not library.save_loaded_asset(material, only_if_is_dirty=False):
                raise RuntimeError('Failed to save corrected sky material')
        return material

    folder, name = SKY_PATH.rsplit("/", 1)
    library.make_directory(folder)
    tools = unreal.AssetToolsHelpers.get_asset_tools()
    material = tools.create_asset(name, folder, unreal.Material, unreal.MaterialFactoryNew())
    if material is None:
        raise RuntimeError("Failed to create CrashBowlConcept sky material")
    material.set_editor_property("two_sided", True)
    material.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
    edit = unreal.MaterialEditingLibrary
    view = edit.create_material_expression(material, unreal.MaterialExpressionCameraVectorWS, -500, 0)
    clouds = edit.create_material_expression(material, unreal.MaterialExpressionCustom, -220, 0)
    clouds.set_editor_property("code", SKY_SHADER)
    clouds.set_editor_property("output_type", unreal.CustomMaterialOutputType.CMOT_FLOAT3)
    entry = unreal.CustomInput()
    entry.set_editor_property("input_name", "ViewDirection")
    clouds.set_editor_property("inputs", [entry])
    assert edit.connect_material_expressions(view, "", clouds, "ViewDirection")
    assert edit.connect_material_property(clouds, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    edit.recompile_material(material)
    if not library.save_loaded_asset(material):
        raise RuntimeError("Failed to save CrashBowlConcept sky material")
    return material
