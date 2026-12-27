"""glove.py 가 만든 글러브 5개와 좌투용 3개(fbx + 가죽 그림 png)를 /Game/Characters/KbuGlove 로 가져온다. tools/human/build.ps1 이 부른다.

환경 변수 KBU_GLOVE_DIR: SM_Glove*.fbx 와 T_Glove*.png 가 있는 폴더.
재질은 그림 하나짜리 바탕 재질(M_KbuGlove)에 글러브마다 인스턴스. 게임 코드는 이 재질을 그대로 쓴다.
"""
import os

import unreal

SRC = os.environ["KBU_GLOVE_DIR"]
ROOT = "/Game/Characters/KbuGlove"
NAMES = ["Pitcher", "Catcher", "First", "Infield", "Outfield"]
LEFTY = [n for n in ("Pitcher", "First", "Outfield") if os.path.exists(os.path.join(SRC, "SM_Glove%sL.fbx" % n))]   # 좌투용 오른손 글러브
lib, mel = unreal.EditorAssetLibrary, unreal.MaterialEditingLibrary
tools = unreal.AssetToolsHelpers.get_asset_tools()
unreal.SystemLibrary.execute_console_command(None, "Interchange.FeatureFlags.Import.FBX 0")
if lib.does_directory_exist(ROOT):
    lib.delete_directory(ROOT)

base = tools.create_asset("M_KbuGlove", ROOT, unreal.Material, unreal.MaterialFactoryNew())
# 앞·뒤 그림(UV0)과 테두리 띠(UV1)를 꼭짓점 색 R 로, 그 결과와 엄지 쪽 옆모습 그림(UV2, SideTex)을 G 로 섞는다 (tools/human/glove.py 와 같은 방식)
def sampler(name, uv, x, y):
    t = mel.create_material_expression(base, unreal.MaterialExpressionTextureSampleParameter2D, x, y)
    t.set_editor_property("parameter_name", name)
    c = mel.create_material_expression(base, unreal.MaterialExpressionTextureCoordinate, x - 200, y)
    c.set_editor_property("coordinate_index", uv)
    mel.connect_material_expressions(c, "", t, "UVs")
    return t
img = sampler("Tex", 0, -700, -200)
rim = sampler("Tex", 1, -700, 100)
side = sampler("SideTex", 2, -700, 400)
vc = mel.create_material_expression(base, unreal.MaterialExpressionVertexColor, -700, 700)
l1 = mel.create_material_expression(base, unreal.MaterialExpressionLinearInterpolate, -350, 0)
mel.connect_material_expressions(img, "RGB", l1, "A")
mel.connect_material_expressions(rim, "RGB", l1, "B")
mel.connect_material_expressions(vc, "R", l1, "Alpha")
l2 = mel.create_material_expression(base, unreal.MaterialExpressionLinearInterpolate, -150, 200)
mel.connect_material_expressions(l1, "", l2, "A")
mel.connect_material_expressions(side, "RGB", l2, "B")
mel.connect_material_expressions(vc, "G", l2, "Alpha")
rough = mel.create_material_expression(base, unreal.MaterialExpressionConstant, -400, 650)
rough.set_editor_property("r", 0.55)
mel.connect_material_property(l2, "", unreal.MaterialProperty.MP_BASE_COLOR)
mel.connect_material_property(rough, "", unreal.MaterialProperty.MP_ROUGHNESS)
base.set_editor_property("two_sided", True)   # 그물 틈으로 안쪽 면도 보인다
mel.recompile_material(base)
lib.save_loaded_asset(base)

tasks = []
for n in NAMES:
    for tn in ("T_Glove%s" % n, "T_Glove%sS" % n):
        if os.path.exists(os.path.join(SRC, tn + ".png")):
            t = unreal.AssetImportTask()
            t.filename = os.path.join(SRC, tn + ".png")
            t.destination_path, t.destination_name = ROOT, tn
            t.automated, t.replace_existing, t.save = True, True, False
            tasks.append(t)
    ui = unreal.FbxImportUI()
    ui.import_mesh, ui.import_as_skeletal, ui.import_animations = True, False, False
    ui.import_materials, ui.import_textures = False, False
    ui.mesh_type_to_import = unreal.FBXImportType.FBXIT_STATIC_MESH
    sm = ui.static_mesh_import_data
    for k, v in (("combine_meshes", True), ("auto_generate_collision", False), ("convert_scene", True),
                 ("import_uniform_scale", 1.0), ("generate_lightmap_u_vs", False),
                 ("vertex_color_import_option", unreal.VertexColorImportOption.REPLACE)):
        sm.set_editor_property(k, v)
    t = unreal.AssetImportTask()
    t.filename = os.path.join(SRC, "SM_Glove%s.fbx" % n)
    t.destination_path, t.destination_name = ROOT, "SM_Glove" + n
    t.automated, t.replace_existing, t.save = True, True, False
    t.options = ui
    tasks.append(t)
    if n in LEFTY:
        t = unreal.AssetImportTask()
        t.filename = os.path.join(SRC, "SM_Glove%sL.fbx" % n)
        t.destination_path, t.destination_name = ROOT, "SM_Glove%sL" % n
        t.automated, t.replace_existing, t.save = True, True, False
        t.options = ui
        tasks.append(t)
tools.import_asset_tasks(tasks)
for n in NAMES:
    mesh = unreal.load_asset("%s/SM_Glove%s" % (ROOT, n))
    tx = unreal.load_asset("%s/T_Glove%s" % (ROOT, n))
    if not mesh or not tx:
        raise RuntimeError("SM_Glove%s / T_Glove%s 를 가져오지 못했습니다" % (n, n))
    lib.save_loaded_asset(tx)
    mi = tools.create_asset("MI_Glove" + n, ROOT, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    mel.set_material_instance_parent(mi, base)
    mel.set_material_instance_texture_parameter_value(mi, "Tex", tx)
    sx = unreal.load_asset("%s/T_Glove%sS" % (ROOT, n))
    if sx:
        lib.save_loaded_asset(sx)
        mel.set_material_instance_texture_parameter_value(mi, "SideTex", sx)
    lib.save_loaded_asset(mi)
    mesh.set_material(0, mi)
    b = mesh.get_bounding_box()
    unreal.log("KBU glove %s box %s %s" % (n, b.min, b.max))
    lib.save_loaded_asset(mesh)
    if n in LEFTY:   # 좌우만 뒤집힌 모형이라 같은 그림 재질
        ml = unreal.load_asset("%s/SM_Glove%sL" % (ROOT, n))
        ml.set_material(0, mi)
        lib.save_loaded_asset(ml)
unreal.log("KBU glove import done")
