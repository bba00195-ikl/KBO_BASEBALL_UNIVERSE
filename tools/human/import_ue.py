"""사람 선수 모형(SKM_KbuHuman.fbx)을 /Game/Characters/KbuHuman 으로 가져온다. tools/human/build.ps1 이 부른다.

환경 변수 KBU_HUMAN_FBX: human.py 가 만든 fbx. 뼈대는 마네킹의 SK_Mannequin 을 그대로 쓴다 (애니메이션 공유).
재질은 색 하나짜리 바탕 재질(M_KbuHuman)에 부위별 인스턴스. 유니폼·양말 색은 경기마다 코드가 바꾼다 (Color).
"""
import os

import unreal

FBX = os.environ["KBU_HUMAN_FBX"]
ROOT = "/Game/Characters/KbuHuman"
lib, mel = unreal.EditorAssetLibrary, unreal.MaterialEditingLibrary
tools = unreal.AssetToolsHelpers.get_asset_tools()
unreal.SystemLibrary.execute_console_command(None, "Interchange.FeatureFlags.Import.FBX 0")
if lib.does_directory_exist(ROOT):
    lib.delete_directory(ROOT)

# 부위: 기본 색(선형), 거칠기, 금속성 없음, 피부만 얇은 반투과 대신 약간 붉은 빛
LOOK = {
    "Skin": ((0.42, 0.25, 0.16), 0.55), "Jersey": ((0.80, 0.80, 0.78), 0.8), "Pants": ((0.80, 0.80, 0.78), 0.8),
    "Socks": ((0.05, 0.05, 0.08), 0.85), "Shoes": ((0.012, 0.012, 0.014), 0.35), "Hair": ((0.012, 0.009, 0.007), 0.7),
    "Eye": ((0.75, 0.73, 0.70), 0.15), "Iris": ((0.03, 0.017, 0.01), 0.1),
}

base = tools.create_asset("M_KbuHuman", ROOT, unreal.Material, unreal.MaterialFactoryNew())
col = mel.create_material_expression(base, unreal.MaterialExpressionVectorParameter, -400, 0)
col.set_editor_property("parameter_name", "Color")
col.set_editor_property("default_value", unreal.LinearColor(0.8, 0.8, 0.8, 1))
rough = mel.create_material_expression(base, unreal.MaterialExpressionScalarParameter, -400, 200)
rough.set_editor_property("parameter_name", "Rough")
rough.set_editor_property("default_value", 0.7)
mel.connect_material_property(col, "", unreal.MaterialProperty.MP_BASE_COLOR)
mel.connect_material_property(rough, "", unreal.MaterialProperty.MP_ROUGHNESS)
base.set_editor_property("used_with_skeletal_mesh", True)
mel.recompile_material(base)
lib.save_loaded_asset(base)
inst = {}
for n, (c, r) in LOOK.items():
    mi = tools.create_asset("MI_Human" + n, ROOT, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    mel.set_material_instance_parent(mi, base)
    mel.set_material_instance_vector_parameter_value(mi, "Color", unreal.LinearColor(*c, 1))
    mel.set_material_instance_scalar_parameter_value(mi, "Rough", r)
    lib.save_loaded_asset(mi)
    inst[n] = mi

ui = unreal.FbxImportUI()
ui.import_mesh, ui.import_as_skeletal, ui.import_animations = True, True, False
ui.import_materials, ui.import_textures = False, False
ui.mesh_type_to_import = unreal.FBXImportType.FBXIT_SKELETAL_MESH
ui.skeleton = unreal.load_asset("/Game/Characters/Mannequins/Meshes/SK_Mannequin")
ui.create_physics_asset = False
sk = ui.skeletal_mesh_import_data
for k, v in (("import_morph_targets", False), ("update_skeleton_reference_pose", False), ("use_t0_as_ref_pose", False),
             ("convert_scene", True), ("import_uniform_scale", 1.0)):
    sk.set_editor_property(k, v)
t = unreal.AssetImportTask()
t.filename, t.destination_path, t.destination_name = FBX, ROOT, "SKM_KbuHuman"
t.automated, t.replace_existing, t.save = True, True, False
t.options = ui
tools.import_asset_tasks([t])
mesh = unreal.load_asset(ROOT + "/SKM_KbuHuman")
if not mesh:
    raise RuntimeError("SKM_KbuHuman 을 가져오지 못했습니다")
mats = []
for m in mesh.get_editor_property("materials"):   # 구조체 사본이라 새로 만들어 통째로 넣는다
    n = str(m.material_slot_name).replace("M_", "")
    mats.append(unreal.SkeletalMaterial(material_interface=inst.get(n), material_slot_name=m.material_slot_name))
mesh.set_editor_property("materials", mats)
b = mesh.get_bounds()
unreal.log("KBU human bounds %s %s skeleton %s slots %s" % (b.origin, b.box_extent, mesh.skeleton.get_path_name(), [str(m.material_slot_name) for m in mats]))
lib.save_loaded_asset(mesh)
unreal.log("KBU import done")
