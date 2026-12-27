"""잠실 모형과 표면 무늬를 언리얼 에셋(/Game/Stadiums)으로 가져온다. tools/stadium/build.ps1 이 부른다.

환경 변수 KBU_STADIUM_SRC: fbx 와 png 가 있는 폴더, KBU_STADIUM_PARK: Jamsil(기본), NewJamsil, Daegu, Landers, Sajik, Gocheok, Changwon, Suwon, Daejeon, Gwangju
NewJamsil 은 잠실야구장 쪽에서 만든 무늬·바탕 재질·의자를 함께 쓰고, 자기 재질(oly*)과 모형만 새로 만든다.
바탕 재질(M_*)은 셰이더를 다시 만드는 데 오래 걸려, 이미 있으면 그대로 쓴다. 바꾸려면 KBU_STADIUM_ALL=1
"""
import os
import re

import unreal

SRC = os.environ["KBU_STADIUM_SRC"]
ROOT = "/Game/Stadiums"
PARK = os.environ.get("KBU_STADIUM_PARK") or "Jamsil"
lib, mel, tools = unreal.EditorAssetLibrary, unreal.MaterialEditingLibrary, unreal.AssetToolsHelpers.get_asset_tools()
if os.environ.get("KBU_STADIUM_ALL") == "1" and lib.does_directory_exist(ROOT):
    lib.delete_directory(ROOT)
if os.environ.get("KBU_STADIUM_ALL") == "ground":   # 그라운드 재질만 새로
    lib.delete_asset(ROOT + "/Materials/M_KbuGround")
    lib.delete_asset(ROOT + "/Materials/M_KbuSurface")
if lib.does_directory_exist(f"{ROOT}/{PARK}"):
    lib.delete_directory(f"{ROOT}/{PARK}")


def bring(files, folder):
    tasks = []
    for f in files:
        t = unreal.AssetImportTask()
        t.filename, t.destination_path = os.path.join(SRC, f), folder
        t.automated, t.replace_existing, t.save = True, True, False
        tasks.append(t)
    tools.import_asset_tasks(tasks)


# --- 표면 무늬 ---
png = sorted(f for f in os.listdir(SRC) if f.endswith(".png"))
if PARK == "Jamsil":
    bring(png, ROOT + "/Textures")
tex = {}
if PARK != "Jamsil":
    png = [f for f in png if f.startswith({"Daegu": "T_DaeguCard", "Landers": "T_Card"}.get(PARK, "-"))]   # 나무의 잎 그림 (trees.py)
    bring(png, ROOT + "/Textures")
    for path in lib.list_assets(ROOT + "/Textures", include_folder=False):
        t = lib.load_asset(path)
        tex[t.get_name()] = t
for f in png:
    n = f[:-4]
    t = tex[n] = lib.load_asset(f"{ROOT}/Textures/{n}")
    if n.startswith(("T_Card", "T_DaeguCard")) and n.endswith("_C"):   # 잎: 멀어져도 성겨지지 않게 투명한 넓이를 지킨다
        t.set_editor_property("srgb", True)
        t.set_editor_property("never_stream", True)
        t.set_editor_property("do_scale_mips_for_alpha_coverage", True)
        t.set_editor_property("alpha_coverage_thresholds", unreal.Vector4(0, 0, 0, 0.4))
        lib.save_loaded_asset(t)
        continue
    t.set_editor_property("srgb", False)
    t.set_editor_property("never_stream", True)   # 첫 화면부터 또렷하게. 다섯 장뿐이라 메모리 부담이 없다
    t.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_NORMALMAP if n.endswith("_N") else unreal.TextureCompressionSettings.TC_MASKS)
    lib.save_loaded_asset(t)

# --- 바탕 재질 ---
P = unreal.MaterialProperty


def new_material(name):
    m = tools.create_asset(name, ROOT + "/Materials", unreal.Material, unreal.MaterialFactoryNew())
    m.set_editor_property("used_with_instanced_static_meshes", True)
    return m


class Graph:
    def __init__(self, m):
        self.m, self.x = m, -200

    def node(self, cls, **props):
        self.x -= 60
        e = mel.create_material_expression(self.m, getattr(unreal, "MaterialExpression" + cls), self.x, (-self.x * 3) % 900)
        for k, v in props.items():
            e.set_editor_property(k, v)
        return e

    def link(self, a, b, pin="", out=""):
        assert mel.connect_material_expressions(a, out, b, pin), (a, b, pin)
        return b

    def op(self, cls, a, b, ao="", bo=""):
        n = self.node(cls)
        self.link(a, n, "A", ao)
        self.link(b, n, "B", bo)
        return n

    def scalar(self, name, v):
        return self.node("ScalarParameter", parameter_name=name, default_value=v)

    def const(self, v):
        return self.node("Constant", r=v)

    def mix(self, amount, sample, pin):
        """1 + (무늬 - 0.5) * 2 * amount"""
        return self.op("Add", self.op("Multiply", self.op("Subtract", sample, self.const(0.5), pin), self.op("Multiply", amount, self.const(2.0))), self.const(1.0))

    def tex(self, name, t, uv, kind):
        n = self.node("TextureSampleParameter2D", parameter_name=name, texture=tex[t], sampler_type=kind)
        self.link(uv, n, "UVs")
        return n

    def out(self, a, prop, pin=""):
        assert mel.connect_material_property(a, pin, prop), prop


MASKS, NORMAL = unreal.MaterialSamplerType.SAMPLERTYPE_MASKS, unreal.MaterialSamplerType.SAMPLERTYPE_NORMAL


def surface(name, world):
    if lib.does_asset_exist(f"{ROOT}/Materials/{name}"):
        return lib.load_asset(f"{ROOT}/Materials/{name}")
    return make_surface(name, world)


def make_surface(name, world):
    """미터 단위 좌표에 잔무늬와 큰 얼룩을 겹친 재질. world 면 위에서 내려다본 세계 좌표를 쓴다."""
    m = new_material(name)
    g = Graph(m)
    if world:
        mask = g.node("ComponentMask", r=True, g=True, b=False, a=False)
        g.link(g.node("WorldPosition"), mask)
        uv = g.op("Multiply", mask, g.const(0.01))
    else:
        uv = g.node("TextureCoordinate")
    fine = g.op("Multiply", uv, g.scalar("Tiling", 0.25))
    wide = g.node("AppendVector")
    g.link(g.scalar("MacroU", 0.07), wide, "A")
    g.link(g.scalar("MacroV", 0.02 if not world else 0.07), wide, "B")
    d = g.tex("Detail", "T_Concrete_D", fine, MASKS)
    far = g.tex("DetailFar", "T_Concrete_D", g.op("Multiply", fine, g.const(0.23)), MASKS)   # 되풀이가 눈에 띄지 않게 다른 크기로 한 번 더
    macro = g.tex("Macro", "T_Macro_D", g.op("Multiply", uv, wide), MASKS)
    n = g.tex("Bump", "T_Concrete_N", fine, NORMAL)
    shade = g.op("Multiply", g.mix(g.scalar("DetailAmount", 1.0), d, "R"), g.mix(g.scalar("FarAmount", 0.6), far, "R"))
    shade = g.op("Multiply", shade, g.mix(g.scalar("MacroAmount", 0.8), macro, "R"))
    if world:   # 손질 자국과 생육 차이: 얼룩보다 작은 몇 미터짜리 변화
        mid = g.tex("Mid", "T_Macro_D", g.op("Multiply", uv, g.scalar("MidTiling", 0.31)), MASKS)
        shade = g.op("Multiply", shade, g.mix(g.scalar("MidAmount", 0.35), mid, "R"))
    else:       # 꼭짓점에 구워 둔 그늘
        shade = g.op("Multiply", shade, g.node("VertexColor"), "", "R")
    shade = g.op("Multiply", shade, g.mix(g.scalar("InstanceAmount", 0.0), g.node("PerInstanceRandom"), ""))
    if world:   # 깎은 결: 가운데는 고르고 경계만 부드럽게 바뀌는 줄무늬
        lane = g.node("DotProduct")
        g.link(uv, lane, "A")
        way = g.node("VectorParameter", parameter_name="StripeWay", default_value=unreal.LinearColor(0, 1, 0, 0))
        mask2 = g.node("ComponentMask", r=True, g=True, b=False, a=False)
        g.link(way, mask2)
        g.link(mask2, lane, "B")
        wave = g.node("Sine", period=1.0)
        g.link(g.op("Multiply", lane, g.scalar("StripeFreq", 1 / 12)), wave)
        edge = g.node("Saturate")
        g.link(g.op("Add", g.op("Multiply", wave, g.const(6.0)), g.const(0.5)), edge)
        shade = g.op("Multiply", shade, g.mix(g.scalar("StripeAmount", 0.0), edge, ""))
        flip = g.node("AppendVector")           # 직각으로 한 번 더 깎아 생기는 바둑판
        g.link(way, flip, "A", "G")
        g.link(g.op("Multiply", way, g.const(-1.0), "R"), flip, "B")
        lane2 = g.op("DotProduct", uv, flip)
        wave2 = g.node("Sine", period=1.0)
        g.link(g.op("Multiply", lane2, g.scalar("StripeFreq", 1 / 12)), wave2)
        edge2 = g.node("Saturate")
        g.link(g.op("Add", g.op("Multiply", wave2, g.const(6.0)), g.const(0.5)), edge2)
        shade = g.op("Multiply", shade, g.mix(g.scalar("CrossAmount", 0.0), edge2, ""))
    color = g.node("VectorParameter", parameter_name="Color", default_value=unreal.LinearColor(0.5, 0.5, 0.5, 1))
    warm = g.node("VectorParameter", parameter_name="Warm", default_value=unreal.LinearColor(1, 1, 1, 1))   # 색조가 치우칠 때 섞는 색
    tone = g.node("LinearInterpolate")
    g.link(g.node("Constant3Vector", constant=unreal.LinearColor(1, 1, 1, 1)), tone, "A")
    g.link(warm, tone, "B")
    sat = g.node("Saturate")
    hue = g.op("Add", g.op("Multiply", g.op("Subtract", macro, g.const(0.5), "B"), g.scalar("PatchAmount", 1.0)), g.const(0.5))
    g.link(g.op("Multiply", g.op("Add", d, hue, "B"), g.const(0.5)), sat)
    g.link(sat, tone, "Alpha")
    base = g.op("Multiply", g.op("Multiply", color, shade), tone)
    g.out(base, P.MP_BASE_COLOR)
    rough = g.node("Saturate")
    g.link(g.op("Multiply", g.scalar("Roughness", 0.85), g.op("Multiply", g.mix(g.const(0.8), d, "G"), g.mix(g.const(0.6), macro, "G"))), rough)
    g.out(rough, P.MP_ROUGHNESS)
    g.out(g.scalar("Metallic", 0.0), P.MP_METALLIC)
    g.out(g.scalar("Specular", 0.4), P.MP_SPECULAR)
    flat = g.node("LinearInterpolate")
    g.link(g.node("Constant3Vector", constant=unreal.LinearColor(0, 0, 1, 1)), flat, "A")
    g.link(n, flat, "B")
    g.link(g.scalar("BumpAmount", 1.0), flat, "Alpha")
    g.out(flat, P.MP_NORMAL)
    g.out(g.op("Multiply", color, g.scalar("Glow", 0.0)), P.MP_EMISSIVE_COLOR)
    mel.recompile_material(m)
    lib.save_loaded_asset(m)
    return m


base_mesh, base_world = surface("M_KbuSurface", False), surface("M_KbuGround", True)
if lib.does_asset_exist(f"{ROOT}/Materials/M_KbuGlass"):
    glass = lib.load_asset(f"{ROOT}/Materials/M_KbuGlass")
else:
    glass = new_material("M_KbuGlass")
    glass.set_editor_property("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)
    glass.set_editor_property("two_sided", True)
    g = Graph(glass)
    g.out(g.node("VectorParameter", parameter_name="Color", default_value=unreal.LinearColor(0.5, 0.6, 0.65, 1)), P.MP_BASE_COLOR)
    g.out(g.scalar("Opacity", 0.18), P.MP_OPACITY)
    g.out(g.const(0.1), P.MP_ROUGHNESS)
    mel.recompile_material(glass)
    lib.save_loaded_asset(glass)

if lib.does_asset_exist(f"{ROOT}/Materials/M_KbuWater"):
    water = lib.load_asset(f"{ROOT}/Materials/M_KbuWater")
else:   # 찰랑이는 물: 여러 방향·크기의 물결을 시간에 따라 흘려 만든 기울기 (메시는 평평하다)
    water = new_material("M_KbuWater")
    g = Graph(water)
    mask = g.node("ComponentMask", r=True, g=True, b=False, a=False)
    g.link(g.node("WorldPosition"), mask)
    pos = g.op("Multiply", mask, g.scalar("Scale", 0.01))
    clock = g.op("Multiply", g.node("Time"), g.scalar("Speed", 1.0))
    nx = ny = None
    for dx, dy, k, spd, amp in ((0.88, 0.47, 0.55, 0.35, 0.10), (-0.39, 0.92, 0.9, 0.5, 0.08), (0.62, -0.78, 1.7, 0.8, 0.06), (-0.95, -0.30, 3.1, 1.2, 0.045), (0.20, 0.98, 5.3, 1.7, 0.03), (0.71, 0.70, 8.9, 2.3, 0.02), (-0.6, 0.8, 13.0, 3.1, 0.012)):
        d = g.node("Constant2Vector", r=dx, g=dy)
        phase = g.op("Add", g.op("Multiply", g.op("DotProduct", pos, d), g.const(k)), g.op("Multiply", clock, g.const(spd)))
        c = g.node("Cosine", period=1.0)
        g.link(phase, c)
        c = g.op("Multiply", c, g.const(amp))
        x, y = g.op("Multiply", c, g.const(dx)), g.op("Multiply", c, g.const(dy))
        nx, ny = (x, y) if nx is None else (g.op("Add", nx, x), g.op("Add", ny, y))
    amount = g.scalar("Ripple", 1.0)
    xy = g.node("AppendVector")
    g.link(g.op("Multiply", nx, amount), xy, "A")
    g.link(g.op("Multiply", ny, amount), xy, "B")
    n3 = g.node("AppendVector")
    g.link(xy, n3, "A")
    g.link(g.const(1.0), n3, "B")
    norm = g.node("Normalize")
    g.link(n3, norm)
    g.out(norm, P.MP_NORMAL)
    color = g.node("VectorParameter", parameter_name="Color", default_value=unreal.LinearColor(0.1, 0.5, 0.55, 1))
    g.out(color, P.MP_BASE_COLOR)
    g.out(g.scalar("Roughness", 0.03), P.MP_ROUGHNESS)
    g.out(g.scalar("Specular", 0.9), P.MP_SPECULAR)
    g.out(g.op("Multiply", color, g.scalar("Glow", 0.12)), P.MP_EMISSIVE_COLOR)
    mel.recompile_material(water)
    lib.save_loaded_asset(water)

netmat = None
if lib.does_asset_exist(f"{ROOT}/Materials/M_KbuNet"):
    netmat = lib.load_asset(f"{ROOT}/Materials/M_KbuNet")
elif PARK == "Changwon":   # 보호망: 막 없이 가는 격자선만 보인다. 세로줄 1.5 m(x·y), 가로줄 1.0 m, 굵기 3 cm
    netmat = new_material("M_KbuNet")
    netmat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)
    netmat.set_editor_property("two_sided", True)
    g = Graph(netmat)
    wp, lines = g.node("WorldPosition"), None
    for ch, step in (("r", 150.0), ("g", 150.0), ("b", 100.0)):
        c = g.node("ComponentMask", **{k: k == ch for k in "rgba"})
        g.link(wp, c)
        f = g.node("Frac")
        g.link(g.op("Divide", c, g.const(step)), f)
        s = g.node("Saturate")
        g.link(g.op("Multiply", f, g.const(step / 3.0)), s)
        o = g.node("OneMinus")
        g.link(s, o)
        if ch != "b":   # 면이 그 축과 나란하면 줄이 넓은 띠가 되므로, 면을 따라 그 좌표가 변하는 만큼만 그린다
            nm = g.node("ComponentMask", **{k: k == ("g" if ch == "r" else "r") for k in "rgba"})
            g.link(g.node("VertexNormalWS"), nm)
            ab, w = g.node("Abs"), g.node("Saturate")
            g.link(nm, ab)
            g.link(g.op("Multiply", g.op("Subtract", ab, g.const(0.25)), g.const(2.0)), w)
            o = g.op("Multiply", o, w)
        lines = o if lines is None else g.op("Max", lines, o)
    g.out(g.node("VectorParameter", parameter_name="Color", default_value=unreal.LinearColor(0.02, 0.02, 0.025, 1)), P.MP_BASE_COLOR)
    g.out(g.op("Multiply", lines, g.scalar("Opacity", 0.6)), P.MP_OPACITY)
    g.out(g.const(0.6), P.MP_ROUGHNESS)
    mel.recompile_material(netmat)
    lib.save_loaded_asset(netmat)

leaf = None
if PARK == "Landers" and os.environ.get("KBU_STADIUM_ALL") == "ground":
    lib.delete_asset(f"{ROOT}/Materials/M_KbuLeaf")
if lib.does_asset_exist(f"{ROOT}/Materials/M_KbuLeaf"):
    leaf = lib.load_asset(f"{ROOT}/Materials/M_KbuLeaf")
elif PARK == "Landers":                          # 잎: 오려 낸 그림, 앞뒤 모두 보이고 햇빛이 지나온다
    leaf = new_material("M_KbuLeaf")
    leaf.set_editor_property("blend_mode", unreal.BlendMode.BLEND_MASKED)
    leaf.set_editor_property("opacity_mask_clip_value", 0.4)
    leaf.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_TWO_SIDED_FOLIAGE)
    leaf.set_editor_property("two_sided", True)
    g = Graph(leaf)
    uv = g.node("TextureCoordinate")
    card = g.tex("Card", "T_CardBroad_C", uv, unreal.MaterialSamplerType.SAMPLERTYPE_COLOR)
    turn = g.node("LinearInterpolate")           # 나무마다 조금씩 다른 색
    g.link(g.node("VectorParameter", parameter_name="Color", default_value=unreal.LinearColor(1, 1, 1, 1)), turn, "A")
    g.link(g.node("VectorParameter", parameter_name="Other", default_value=unreal.LinearColor(1, 1, 1, 1)), turn, "B")
    g.link(g.node("PerInstanceRandom"), turn, "Alpha")
    base = g.op("Multiply", g.op("Multiply", card, turn, "RGB"), g.node("VertexColor"), "", "R")
    g.out(base, P.MP_BASE_COLOR)
    g.out(g.op("Multiply", base, g.node("VectorParameter", parameter_name="Through", default_value=unreal.LinearColor(0.95, 1.05, 0.40, 1))), P.MP_SUBSURFACE_COLOR)
    g.out(card, P.MP_OPACITY_MASK, "A")
    g.out(g.op("Multiply", g.tex("CardN", "T_CardBroad_N", uv, NORMAL), g.node("TwoSidedSign")), P.MP_NORMAL)   # 뒷면도 나무 둘레의 법선을 그대로 쓴다
    g.out(g.scalar("Roughness", 0.72), P.MP_ROUGHNESS)
    g.out(g.scalar("Specular", 0.22), P.MP_SPECULAR)
    mel.recompile_material(leaf)
    lib.save_loaded_asset(leaf)


def photo(name, path, lit=False):
    """사진 한 장을 그대로 입힌 재질. 셰이더를 만들어야 해서 처음 한 번은 materials 단계에서 부른다"""
    t = unreal.AssetImportTask()
    t.filename, t.destination_path, t.destination_name = path, ROOT + "/Textures", "T_" + name
    t.automated, t.replace_existing, t.save = True, True, False
    tools.import_asset_tasks([t])
    image = tex["T_" + name] = lib.load_asset(f"{ROOT}/Textures/T_{name}")
    image.set_editor_property("srgb", True)
    image.set_editor_property("never_stream", True)
    if name.startswith(("ParkAds_", "ParkFlags_")) or (PARK == "Jamsil" and name in ("JamsilAds","JamsilGrassAd","JamsilFlags","JamsilAdsDoosan")):
        image.set_editor_property("mip_gen_settings", unreal.TextureMipGenSettings.TMGS_SIMPLE_AVERAGE)
    lib.save_loaded_asset(image)
    if lib.does_asset_exist(f"{ROOT}/Materials/M_{name}"):
        m = lib.load_asset(f"{ROOT}/Materials/M_{name}")
        if not lit or "Glow" in [str(k) for k in mel.get_scalar_parameter_names(m)]:
            return m
        mel.delete_all_material_expressions(m)
    else:
        m = new_material("M_" + name)
    g = Graph(m)
    s = g.tex("Photo", "T_" + name, g.node("TextureCoordinate"), unreal.MaterialSamplerType.SAMPLERTYPE_COLOR)
    if name.startswith("ParkFlags_") or (PARK == "Jamsil" and name == "JamsilFlags"):
        m.set_editor_property("two_sided", True)
    if name.startswith("ParkAds_") or (PARK == "Jamsil" and name == "JamsilGrassAd"):
        m.set_editor_property("blend_mode", unreal.BlendMode.BLEND_MASKED)
        g.out(s, P.MP_OPACITY_MASK, "A")
    g.out(g.op("Multiply", s, g.const(0.85), "RGB"), P.MP_BASE_COLOR)
    g.out(g.const(0.88), P.MP_ROUGHNESS)
    g.out(g.const(0.2), P.MP_SPECULAR)
    if lit:   # 밤에 켜지는 광고판
        g.out(g.op("Multiply", s, g.scalar("Glow", 0.0), "RGB"), P.MP_EMISSIVE_COLOR)
    mel.recompile_material(m)
    lib.save_loaded_asset(m)
    return m


def facade(name, path, tile):
    """그림 한 장을 벽·지붕에 tile m 마다 되풀이해 입힌다. 모형의 UV 는 m 단위(벽: 벽을 따라 간 거리와 높이, 지붕: x·y)"""
    t = unreal.AssetImportTask()
    t.filename, t.destination_path, t.destination_name = path, ROOT + "/Textures", "T_" + name
    t.automated, t.replace_existing, t.save = True, True, False
    tools.import_asset_tasks([t])
    image = tex["T_" + name] = lib.load_asset(f"{ROOT}/Textures/T_{name}")
    image.set_editor_property("srgb", True)
    lib.save_loaded_asset(image)
    if lib.does_asset_exist(f"{ROOT}/Materials/M_{name}"):
        return lib.load_asset(f"{ROOT}/Materials/M_{name}")
    m = new_material("M_" + name)
    g = Graph(m)
    uv = g.node("TextureCoordinate", u_tiling=1.0 / tile, v_tiling=1.0 / tile)    # FBX 를 들여올 때 V 가 1 - V 로 뒤집혀, 그대로 두면 그림의 위가 벽의 위로 온다
    s = g.tex("Photo", "T_" + name, uv, unreal.MaterialSamplerType.SAMPLERTYPE_COLOR)
    g.out(s, P.MP_BASE_COLOR)
    g.out(g.const(0.35 if "panel" in name else 0.85), P.MP_ROUGHNESS)    # 태양광 판은 유리라 매끈하게
    g.out(g.const(0.5 if "panel" in name else 0.3), P.MP_SPECULAR)
    mel.recompile_material(m)
    lib.save_loaded_asset(m)
    return m


FACADES = {}
if PARK not in ("Jamsil", "Sajik"):
    base = os.path.join(os.path.dirname(os.path.abspath(__file__)), PARK.lower() + "_ads")
    if os.path.isfile(base + ".json") and os.path.isfile(base + ".png"):
        FACADES["parkads"] = FACADES["parkglow"] = photo("ParkAds_" + PARK, base + ".png", lit=True)
        if PARK == "NewJamsil" and os.path.isfile(base + "_doosan.png"):
            photo("ParkAds_NewJamsil_Doosan", base + "_doosan.png", lit=True)
    flags = os.path.join(SRC, "ParkFlags_" + PARK + ".png")
    if os.path.isfile(flags):
        FACADES["parkflags"] = photo("ParkFlags_" + PARK, flags)
if PARK == "Jamsil":
    # 지평선에서 위로 갈수록 어두워지는 밤하늘
    if not lib.does_asset_exist(ROOT + "/Materials/M_JamsilSky"):
        m = new_material("M_JamsilSky")
        m.set_editor_property("two_sided", True)
        m.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
        g = Graph(m)
        def sky_color(r, g_, b):
            return g.node("Constant3Vector", constant=unreal.LinearColor(r, g_, b, 1))
        z = g.op("DotProduct", g.node("CameraVectorWS"), sky_color(0, 0, 1))
        fade = g.link(g.op("Multiply", g.link(z, g.node("Abs")), g.const(5)), g.node("Saturate"))
        sky = g.op("LinearInterpolate", sky_color(.005,.007,.012), sky_color(.002,.003,.005))
        g.link(fade, sky, "Alpha")
        g.out(sky, P.MP_EMISSIVE_COLOR)
        mel.recompile_material(m)
        lib.save_loaded_asset(m)
    FACADES["jsky"] = lib.load_asset(ROOT + "/Materials/M_JamsilSky")
    ad_base = os.path.join(os.path.dirname(os.path.abspath(__file__)), "jamsil_ads")
    FACADES["jsflag"] = photo("JamsilFlags", ad_base + "_flags.png")
    if os.path.isfile(ad_base + "_doosan.png"):
        photo("JamsilAdsDoosan", ad_base + "_doosan.png")
    if os.path.isfile(ad_base + ".json") and os.path.isfile(ad_base + ".png"):
        FACADES["jsads"] = photo("JamsilAds", ad_base + ".png")
        FACADES["jsgrassad"] = photo("JamsilGrassAd", ad_base + "_grass.png")
        # 같은 그림에서 조명탑 네 면만 발광한다. 낮에는 기존 사진 재질을 쓴다.
        for suffix in ("", "Doosan"):
            source = "T_JamsilAds" + suffix
            name = "M_JamsilBox" + suffix
            if source in tex and not lib.does_asset_exist(ROOT + "/Materials/" + name):
                m = new_material(name)
                g = Graph(m)
                sample = g.tex("Photo", source, g.node("TextureCoordinate"), unreal.MaterialSamplerType.SAMPLERTYPE_COLOR)
                g.out(g.op("Multiply", sample, g.const(.85), "RGB"), P.MP_BASE_COLOR)
                g.out(g.const(.88), P.MP_ROUGHNESS)
                g.out(g.const(.2), P.MP_SPECULAR)
                g.out(g.op("Multiply", sample, g.scalar("Glow", 0.0), "RGB"), P.MP_EMISSIVE_COLOR)
                mel.recompile_material(m)
                lib.save_loaded_asset(m)

if PARK == "Changwon":   # [36차 채점 뒤, 사용자 지시] 주변 건물 외벽·지붕: 실제 사진을 보고 만든 반복 그림 (tools/stadium/cw_tex)
    for key, tile in (("cwtapt", 12.0), ("cwtapt2", 12.0), ("cwtoff", 12.0), ("cwtlow", 9.0), ("cwtlow2", 9.0), ("cwtroof", 16.0), ("cwpanel", 7.0)):
        path = os.path.join(os.path.dirname(os.path.abspath(__file__)), "cw_tex", key + ".png")
        if os.path.exists(path):
            FACADES[key] = facade("Cw_" + key + ("b" if key == "cwpanel" else ""), path, tile)


if PARK == "Daegu":
    mural = photo("DaeguMural", os.path.join(os.path.dirname(os.path.abspath(__file__)), "mural_lee.png"))   # 이승엽 벽화
    if lib.does_asset_exist(f"{ROOT}/Materials/M_DaeguLeaf"):
        leaf = lib.load_asset(f"{ROOT}/Materials/M_DaeguLeaf")
    else:                                         # 잎: 오려 낸 그림, 앞뒤 모두 보이고 햇빛이 지나온다
        leaf = new_material("M_DaeguLeaf")
        leaf.set_editor_property("blend_mode", unreal.BlendMode.BLEND_MASKED)
        leaf.set_editor_property("opacity_mask_clip_value", 0.4)
        leaf.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_TWO_SIDED_FOLIAGE)
        leaf.set_editor_property("two_sided", True)
        g = Graph(leaf)
        uv = g.node("TextureCoordinate")
        card = g.tex("Card", "T_DaeguCardBroad_C", uv, unreal.MaterialSamplerType.SAMPLERTYPE_COLOR)
        turn = g.node("LinearInterpolate")        # 나무마다 조금씩 다른 색
        g.link(g.node("VectorParameter", parameter_name="Color", default_value=unreal.LinearColor(1, 1, 1, 1)), turn, "A")
        g.link(g.node("VectorParameter", parameter_name="Other", default_value=unreal.LinearColor(1, 1, 1, 1)), turn, "B")
        g.link(g.node("PerInstanceRandom"), turn, "Alpha")
        base = g.op("Multiply", g.op("Multiply", card, turn, "RGB"), g.node("VertexColor"), "", "R")
        g.out(base, P.MP_BASE_COLOR)
        g.out(g.op("Multiply", base, g.node("VectorParameter", parameter_name="Through", default_value=unreal.LinearColor(0.95, 1.05, 0.40, 1))), P.MP_SUBSURFACE_COLOR)
        g.out(card, P.MP_OPACITY_MASK, "A")
        g.out(g.op("Multiply", g.tex("CardN", "T_DaeguCardBroad_N", uv, NORMAL), g.node("TwoSidedSign")), P.MP_NORMAL)   # 뒷면도 나무 둘레의 법선을 그대로 쓴다
        g.out(g.scalar("Roughness", 0.72), P.MP_ROUGHNESS)
        g.out(g.scalar("Specular", 0.22), P.MP_SPECULAR)
        mel.recompile_material(leaf)
        lib.save_loaded_asset(leaf)

leafy = None
ads = os.path.join(os.path.dirname(os.path.abspath(__file__)), "sajik_ads.png")   # 실제 광고. 상표라 저장소에는 없다
if PARK == "Sajik" and os.path.exists(ads):
    ads = photo("SajAds", ads, True)
if PARK == "Sajik":   # 잎이 그려진 판: 잎 모양대로 오려 내고, 빛이 조금 비쳐 나온다
    if not lib.does_asset_exist(f"{ROOT}/Textures/T_SajLeaf") or os.environ.get("KBU_STADIUM_STEP") != "materials":
        bring(["T_SajLeaf.png"], ROOT + "/Textures")
    t = tex["T_SajLeaf"] = lib.load_asset(f"{ROOT}/Textures/T_SajLeaf")
    t.set_editor_property("srgb", True)
    t.set_editor_property("never_stream", True)
    t.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_DEFAULT)
    t.set_editor_property("alpha_coverage_thresholds", unreal.Vector4(0, 0, 0, 0.33))   # 멀어져도 잎이 성겨지지 않는다
    lib.save_loaded_asset(t)
    if lib.does_asset_exist(f"{ROOT}/Materials/M_SajLeaf"):
        leafy = lib.load_asset(f"{ROOT}/Materials/M_SajLeaf")
    else:
        leafy = new_material("M_SajLeaf")
        leafy.set_editor_property("blend_mode", unreal.BlendMode.BLEND_MASKED)
        leafy.set_editor_property("opacity_mask_clip_value", 0.33)
        leafy.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_TWO_SIDED_FOLIAGE)
        g = Graph(leafy)
        leaf = g.tex("Leaf", "T_SajLeaf", g.node("TextureCoordinate"), unreal.MaterialSamplerType.SAMPLERTYPE_COLOR)
        tint = g.op("Multiply", g.node("VectorParameter", parameter_name="Color", default_value=unreal.LinearColor(0.08, 0.12, 0.04, 1)), g.scalar("Bright", 2.2))
        one = g.op("Multiply", g.op("Multiply", leaf, tint), g.mix(g.scalar("InstanceAmount", 0.30), g.node("PerInstanceRandom"), ""))
        one = g.op("Multiply", one, g.node("VertexColor"), "", "R")
        g.out(one, P.MP_BASE_COLOR)
        g.out(leaf, P.MP_OPACITY_MASK, "A")
        g.out(g.op("Multiply", one, g.scalar("Through", 0.45)), P.MP_SUBSURFACE_COLOR)
        g.out(g.const(0.78), P.MP_ROUGHNESS)
        g.out(g.const(0.18), P.MP_SPECULAR)
        mel.recompile_material(leafy)
        lib.save_loaded_asset(leafy)

if os.environ.get("KBU_STADIUM_STEP") == "materials":   # 셰이더가 필요한 일은 여기까지. 나머지는 화면 없이 한다
    unreal.log("KBU materials done")
    raise SystemExit(0)

# --- 표면별 값: (무늬, 한 장 크기 m, 거칠기, 금속, 잔무늬, 얼룩, 요철) ---
KIND = {
    "concrete": ("Concrete", 4, 0.88, 0, 0.75, 0.5, 0.8), "metal": ("Paint", 2, 0.50, 0.25, 1.0, 0.5, 1.0), "paint": ("Paint", 2, 0.55, 0, 1.0, 0.45, 1.0),
    "plastic": ("Paint", 0.7, 0.38, 0, 0.8, 0.0, 0.6), "cloth": ("Paint", 0.5, 0.92, 0, 1.0, 0.0, 0.0), "glass": ("Paint", 3, 0.10, 0.2, 0.5, 0.2, 0.2),
    "dirt": ("Dirt", 3, 0.95, 0, 1.0, 0.7, 1.0), "grass": ("Grass", 2, 0.85, 0, 0.8, 0.7, 0.8), "road": ("Dirt", 4, 0.93, 0, 0.7, 0.9, 0.5),
}
OF = dict(truss="metal", fascia="metal", kbo_red="paint", kbo_dark="paint", kbo_yellow="paint", kbo_amber="paint", kbo_blue="paint", kbo_sky="paint", wood="paint", booth="paint", sky="paint", concrete="concrete", step="concrete", white="concrete", roof="metal", steel="metal", rail="metal", tower="concrete", glass="glass", window="glass",
          dirt="dirt", track="dirt", turf="grass", tree="grass", hill="grass", road="road", seat="plastic", label="plastic", plate="plastic", bat="plastic",
          bench="dirt", seam="metal", soft="paint", water="glass", glasswall="glass", lane="paint", lawn="grass", leaf="grass", olyroof="metal", olyunder="metal", olytruss="paint", olymark="paint", olywhite="concrete", olyconc="concrete", olystep="concrete", olyseam="concrete", olyplant="grass", olypave="road", olypaveb="concrete", olydeck="concrete", olyrim="metal", olydome="metal", olyrib="concrete", olywall="concrete", olyslab="concrete", olytrack="dirt", olycourt="dirt", olywarn="dirt", olygrid="metal", olyasphalt="road", olywood="grass", olyclub="cloth", olycity="road", olygap="paint", olycushion="cloth", olycarpet="cloth", olypipe="metal", olydesk="paint", olytable="paint", olyfence="cloth", olyfold="concrete", trunk="dirt", paving="concrete", curb="concrete", shirt="cloth", pants="cloth", skin="cloth", hair="cloth",
          lanconc="concrete", lanstep="concrete", lanwall="concrete", lanbeige="concrete", lanpink="concrete", lanpave="concrete", lancurb="concrete", lanstad="concrete", lanstadb="concrete", landrum="concrete", lanpier="paint", langlassb="paint", lanmemb="cloth", lanmastb="metal", lanhousing="paint", lanapt="concrete", lanaptb="concrete", lanaptc="concrete",
          lanrail="metal", lantruss="metal", lanmast="metal", lanframer="metal", lanframeb="metal", landome="metal", lanledge="paint", langlass="paint",
          langreen="paint", lanred="paint", lanyellow="paint", lanorange="paint", lansky="paint", lannavy="paint", lanlime="paint", lanpurple="paint", lanwood="paint", lanredfloor="paint", lanmark="paint", lanlogo="paint", lanmarka="paint", lanmarkb="paint", lanmarkc="paint", lanmarkd="paint", lanline="paint",
          lanpad="cloth", lanpadb="cloth", lanroof="cloth", lanunder="cloth", lanmem="cloth", lanthatch="cloth",
          langrassa="grass", langrassb="grass", lanturf="grass", lanturfr="grass", lanlawn="grass", lanolive="paint", lanbush="grass", lanwood2="grass", lanhill="grass",
          lantrack="dirt", landrag="dirt", landry="dirt", lanwet="dirt", lanrake="dirt", lantrackb="dirt", langrime="cloth", langrimeb="dirt",
          lanasphalt="road", lancity="road", lanroad="road",
          dgblue="plastic", dgazure="plastic", dgteal="plastic", dgvip="plastic", dgdesk="plastic", dgdeskt="plastic", dgconc="concrete", dgstep="concrete", dgwhite="concrete", dgbeam="concrete", dgskin="metal", dgskinb="metal", dgroof="metal", dgunder="metal", dgtruss="metal", dgdark="paint",
          dgpad="cloth", dgnavy="cloth", dgglass="glass", dgwin="glass", dgledge="metal", dgrail="metal", dgpipe="metal", dgstage="plastic", dglive="grass", dgtent="cloth", dgwall="concrete", dgfloor="concrete", dgrubber="concrete",
          dgtrack="dirt", dgpave="concrete", dgroad="road", dgbike="road", dghill="grass", dgsoil="dirt", dglawn="grass", dgwater="glass", dgpark="concrete", dgcity="concrete", dgmount="grass")


OF.update({"sw" + k[3:]: v for k, v in list(OF.items()) if re.match("lan(?!e$)", k)}, swlawn="grass", swteal="paint", swwood="paint", swbrick="concrete", swroofb="metal", swscreen="paint", swneon="paint", swtenta="cloth", swtentb="cloth", swtentc="cloth", swkta="paint", swktb="paint", swswap="paint")
OF.update({"dj" + k[2:]: v for k, v in list(OF.items()) if k.startswith("sw")}, djglassd="glass", djglassb="glass", djcanopy="metal", djcanopyb="metal", djsteel2="metal", djsilver="metal", djframe="metal", djpath="dirt", djroad="road", djdeck="concrete", djroofl="concrete", djsidewalk="concrete", djhill="grass", djhillb="grass", djhillc="paint")
OF.update({"sajcar" + k: "plastic" for k in ("white", "silver", "gray", "black", "navy", "blue", "red", "yellow", "green", "tyre", "lamp", "tail", "plate")}, sajcarglass="glass", sajcarhub="metal")
OF.update({"saj" + k: v for k, v in dict(khaki="cloth", wina="glass", winb="glass", winc="glass", edge="concrete", crown="concrete", sodium="paint", neonr="paint", neonw="paint", neonb="paint", neong="paint", head="paint", tail="paint", night="glass", room="paint", tower="paint", pine="paint", trunk="dirt", truss="paint", gold="paint", mint="paint", orange="cloth", violet="paint", maroon="paint", pad="cloth", green="paint", track="dirt", wall="concrete", navy="paint", red="paint", rubber="paint", rim="concrete", stage="concrete", plush="cloth", pool="metal", gym="metal", gymroof="metal", shell="cloth", deck="concrete",
                                         asphalt="road", wood="grass", far="grass", city="road", clay="dirt", apt="concrete", aptb="concrete", aptc="concrete", rooftop="concrete", roofgray="concrete", brick="concrete", glass="glass",
                                         lime="concrete", soffit="concrete", soffit2="concrete", fin="concrete", cream="concrete", creamwall="concrete", stone="concrete", brickpave="concrete", sky="paint", bronze="metal", blue="paint", woodbrown="paint", tarp="cloth", conc="concrete", step="concrete", cedar="grass", tan="concrete", dug="metal", gap="concrete", aisle="concrete", table="paint", board="paint", dirt="dirt", grassl="grass", grassr="grass", frame="paint", clock="paint").items()})

OF.update({"cw" + k: v for k, v in dict(step="concrete", aisle="concrete", conc="concrete", slab="concrete", soffit="concrete", dark="paint", room="paint", box="paint", pad="cloth", navy="paint", blue="paint", eye="paint", led="paint", rail="metal", table="paint", desk="paint", curb="concrete", terrace="grass", roof="concrete", frame="paint", panel="paint",
                                        truss="paint", glass="glass", mull="metal", track="dirt", band="dirt", turf="grass", floor="concrete", facade="concrete", louver="metal", sign="paint", board="paint", framed="paint", orange="paint", bronze="paint", asphalt="road", city="road", wood="grass", far="grass", sea="glass", clay="dirt",
                                        apt="concrete", aptb="concrete", aptc="concrete", rooftop="paint", roofgray="concrete", brick="concrete", teal="paint", gap="concrete", tan="concrete", tand="concrete", red="paint", mart="concrete", martb="paint", old="paint", olds="plastic", plaza="concrete", bark="dirt", hedge="grass", dry="grass", water="glass", bank="grass", path="concrete", walk="concrete", flower="grass", flowerb="grass", seatold="plastic", fabric="cloth", tower2="paint", roofred="paint", roofblue="paint").items()})


def linear(rgb):
    v = [int(rgb[i:i + 2], 16) / 255 for i in (0, 2, 4)]
    return unreal.LinearColor(*[c / 12.92 if c <= 0.04045 else ((c + 0.055) / 1.055) ** 2.4 for c in v], 1)


made = {}


OWN = re.compile({"NewJamsil": "oly", "Daegu": "dg", "Landers": "lan(?!e$)", "Sajik": "saj", "Gocheok": "gc", "Changwon": "cw", "Suwon": "sw", "Daejeon": "dj", "Gwangju": "gj"}.get(PARK, ""))   # 이 구장에만 있는 재질


def instance(name, parent, color, kind=None, **over):
    path = f"{ROOT}/Materials/MI_{name}"
    if name in made:
        return made[name]
    mi = lib.load_asset(path) if lib.does_asset_exist(path) else tools.create_asset(f"MI_{name}", ROOT + "/Materials", unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    made[name] = mi
    if PARK != "Jamsil" and not OWN.match(name) and mi.get_editor_property("parent"):   # 함께 쓰는 재질은 건드리지 않는다
        return mi
    mel.set_material_instance_parent(mi, parent)
    mel.set_material_instance_vector_parameter_value(mi, "Color", color)
    if kind:
        t, size, rough, metal, fine, macro, bump = KIND[kind]
        for pin, suffix in (("Detail", "D"), ("DetailFar", "D"), ("Bump", "N")):
            mel.set_material_instance_texture_parameter_value(mi, pin, tex[f"T_{t}_{suffix}"])
        over = {"Tiling": 1 / size, "Roughness": rough, "Metallic": metal, "DetailAmount": fine, "FarAmount": fine * 0.6, "MacroAmount": macro, "BumpAmount": bump, **over}
    for k, v in over.items():
        mel.set_material_instance_scalar_parameter_value(mi, k, v)
    mel.update_material_instance(mi)
    lib.save_loaded_asset(mi)
    return mi


# 깎은 잔디는 밝은 줄과 어두운 줄이 또렷하다. Field_Jamsil 은 홈에서 중견수 쪽으로 6m 폭 줄무늬
for name, rgb, kind, over in (
        ("Field_Grass", "41602F", "grass", {}), ("Field_GrassLight", "4D7038", "grass", {}), ("Field_Jamsil", "4A6A35", "grass", {"StripeAmount": 0.085, "CrossAmount": 0.085, "StripeFreq": 1 / 11}),
        ("Field_Turf", "43612F", "grass", {"StripeAmount": 0.085, "CrossAmount": 0.085, "StripeFreq": 1 / 11}),   # 홈 뒤 인조잔디: 잔디와 이어지고 조금만 짙다
        ("Field_Infield", "4A6A35", "grass", {"StripeAmount": 0.085, "CrossAmount": 0.085, "StripeFreq": 1 / 4.5}),
        ("Field_Dirt", "AB7353", "dirt", {"MacroAmount": 0.32, "MidAmount": 0.42, "MidTiling": 0.21}), ("Field_Chalk", "E9E7E0", "dirt", {"DetailAmount": 0.9, "MacroAmount": 0.2})):
    mi = instance(name, base_world, linear(rgb), kind, **{"Specular": 0.15, "MacroAmount": 0.16, "FarAmount": 0.25, "MidAmount": 0.16, **over})
    if kind == "grass":
        mel.set_material_instance_vector_parameter_value(mi, "Warm", unreal.LinearColor(1.22, 1.06, 0.80, 1))
        mel.set_material_instance_scalar_parameter_value(mi, "PatchAmount", 1.3)
        if "Stripe" in "".join(over):   # 파울 라인과 나란하게 깎는다
            mel.set_material_instance_vector_parameter_value(mi, "StripeWay", unreal.LinearColor(0.7071, 0.7071, 0, 0))
        mel.update_material_instance(mi)
        lib.save_loaded_asset(mi)


if PARK == "Sajik":   # 가운데는 홈에서 중견수 쪽으로 곧게, 좌우는 엇갈리게 깎는다
    for name, freq, cut, way in (("sajgrass", 1 / 6, 0.13, (0, 1)), ("sajinfield", 1 / 4, 0.12, (0, 1)), ("sajgrassl", 1 / 7, 0.11, (0.883, -0.469)), ("sajgrassr", 1 / 7, 0.11, (0.883, 0.469))):
        mi = instance(name, base_world, linear("374F2E"), "grass", Specular=0.15, MacroAmount=0.24, FarAmount=0.25, MidAmount=0.18, StripeAmount=cut, CrossAmount=0.0, StripeFreq=freq)
        mel.set_material_instance_vector_parameter_value(mi, "Warm", unreal.LinearColor(1.14, 1.05, 0.86, 1))
        mel.set_material_instance_scalar_parameter_value(mi, "PatchAmount", 1.3)
        mel.set_material_instance_vector_parameter_value(mi, "StripeWay", unreal.LinearColor(*way, 0, 0))
        mel.update_material_instance(mi)
        lib.save_loaded_asset(mi)
    instance("sajdirt", base_world, linear("523A31"), "dirt", Specular=0.15, MacroAmount=0.25, FarAmount=0.25, MidAmount=0.28, MidTiling=0.17)   # 붉은 기가 도는 짙은 흙


if PARK == "Changwon":   # 홈에서 중견수 쪽 줄무늬에 가로줄을 엷게 겹친다 [2025년 사진]
    for name, freq, cut, cross, way in (("cwgrass", 1 / 3.8, 0.13, 0.04, (0, 1)), ("cwinfield", 1 / 2.2, 0.085, 0.085, (0.7071, 0.7071))):   # [23차 채점] 내야는 베이스 선과 나란한 촘촘한 마름모 격자
        mi = instance(name, base_world, linear("3F5A2B"), "grass", Roughness=1.6, Specular=0.04, MacroAmount=0.05, FarAmount=0.10, MidAmount=0.08, DetailAmount=1.25, BumpAmount=1.2, StripeAmount=cut, CrossAmount=cross, StripeFreq=freq)   # [33차 채점] 가까이·멀리 모두 잔디 결이 조금 더 보이게
        mel.set_material_instance_vector_parameter_value(mi, "Warm", unreal.LinearColor(1.14, 1.05, 0.82, 1))
        mel.set_material_instance_scalar_parameter_value(mi, "PatchAmount", 0.3)
        mel.set_material_instance_vector_parameter_value(mi, "StripeWay", unreal.LinearColor(*way, 0, 0))
        mel.update_material_instance(mi)
        lib.save_loaded_asset(mi)
    instance("cwdirt", base_world, linear("84603F"), "dirt", Specular=0.15, MacroAmount=0.32, FarAmount=0.25, MidAmount=0.36, MidTiling=0.17)   # [25차 채점] 얼룩은 조금만   # 밝은 모랫빛 갈색
    instance("cwdirtwear", base_world, linear("78573A"), "dirt", Specular=0.12, MacroAmount=0.45, FarAmount=0.25, MidAmount=0.5, MidTiling=0.3, DetailAmount=1.4, BumpAmount=1.4)   # [33차 채점] 타석·베이스 둘레의 밟힌 흙: 조금 짙고 거칠다


if PARK == "Landers":   # 게임이 까는 판: 내야 잔디, 짙은 적갈색 흙, 마운드
    for name, rgb, kind, over in (("lanfieldgrass", "547434", "grass", {}), ("lanfieldin", "50722F", "grass", {"StripeAmount": 0.05, "CrossAmount": 0.03, "DetailAmount": 1.5, "BumpAmount": 1.4, "StripeFreq": 1 / 4.5}),
                                  ("lanfielddirt", "744A33", "dirt", {"DetailAmount": 1.5, "BumpAmount": 1.5, "MacroAmount": 0.30, "MidAmount": 0.36, "MidTiling": 0.21}), ("lanfieldmound", "94694F", "dirt", {"MacroAmount": 0.25, "MidAmount": 0.25})):
        mi = instance(name, base_world, linear(rgb), kind, **{"Specular": 0.15, "MacroAmount": 0.20, "FarAmount": 0.10, "MidAmount": 0.12, **over})
        if kind == "grass":
            mel.set_material_instance_vector_parameter_value(mi, "Warm", unreal.LinearColor(1.22, 1.06, 0.80, 1))
            mel.set_material_instance_scalar_parameter_value(mi, "PatchAmount", 1.3)
            mel.set_material_instance_vector_parameter_value(mi, "StripeWay", unreal.LinearColor(0.7071, 0.7071, 0, 0))
            mel.update_material_instance(mi)
            lib.save_loaded_asset(mi)


if PARK == "Suwon":   # 게임이 까는 판: 천연잔디, 붉은 갈색 흙, 마운드 (2026년 시즌 전 새로 깐 내야 흙)
    for name, rgb, kind, over in (("swfieldgrass", "466634", "grass", {"DetailAmount": 1.4, "BumpAmount": 1.3, "MacroAmount": 0.32, "MidAmount": 0.25}), ("swfieldin", "4A6B35", "grass", {"StripeAmount": 0.05, "CrossAmount": 0.03, "DetailAmount": 1.5, "BumpAmount": 1.4, "StripeFreq": 1 / 4.5}),
                                  ("swfielddirt", "805439", "dirt", {"DetailAmount": 1.8, "BumpAmount": 1.9, "MacroAmount": 0.30, "MidAmount": 0.36, "MidTiling": 0.21}), ("swfieldmound", "9A6448", "dirt", {"MacroAmount": 0.25, "MidAmount": 0.25})):
        mi = instance(name, base_world, linear(rgb), kind, **{"Specular": 0.15, "MacroAmount": 0.20, "FarAmount": 0.10, "MidAmount": 0.12, **over})
        if kind == "grass":
            mel.set_material_instance_vector_parameter_value(mi, "Warm", unreal.LinearColor(1.18, 1.05, 0.82, 1))
            mel.set_material_instance_scalar_parameter_value(mi, "PatchAmount", 1.1)
            mel.set_material_instance_vector_parameter_value(mi, "StripeWay", unreal.LinearColor(0.7071, 0.7071, 0, 0))
            mel.update_material_instance(mi)
            lib.save_loaded_asset(mi)


if PARK == "Daegu":   # 게임이 까는 판: 채도 낮은 천연잔디, 밝은 모랫빛 흙 [사진 r5, dg_in2 채점]
    for name, rgb, kind, over in (("dgfieldgrass", "426634", "grass", {"DetailAmount": 1.4, "BumpAmount": 1.3, "MacroAmount": 0.14, "MidAmount": 0.10, "CrossAmount": 0.08, "StripeAmount": 0.08, "StripeFreq": 1 / 9}),   # [dg_in3 채점] 얼룩 줄이고 고른 격자 깎기
                                  ("dgfieldin", "466A37", "grass", {"StripeAmount": 0.06, "CrossAmount": 0.05, "StripeFreq": 1 / 4.5, "DetailAmount": 1.5, "BumpAmount": 1.4}),
                                  ("dgfielddirt", "AA8A68", "dirt", {"DetailAmount": 1.3, "BumpAmount": 1.6, "MacroAmount": 0.14, "MidAmount": 0.16, "MidTiling": 0.21}), ("dgfieldmound", "A27F60", "dirt", {"MacroAmount": 0.25, "MidAmount": 0.25})):
        mi = instance(name, base_world, linear(rgb), kind, **{"Specular": 0.15, "MacroAmount": 0.20, "FarAmount": 0.10, "MidAmount": 0.12, **over})
        if kind == "grass":
            mel.set_material_instance_vector_parameter_value(mi, "Warm", unreal.LinearColor(1.06, 1.02, 0.92, 1))
            mel.set_material_instance_scalar_parameter_value(mi, "PatchAmount", 0.3)
            mel.set_material_instance_vector_parameter_value(mi, "StripeWay", unreal.LinearColor(0, 1, 0, 0))
            mel.update_material_instance(mi)
            lib.save_loaded_asset(mi)


if PARK in ("Daejeon", "Gwangju"):   # 게임이 까는 판: 천연잔디, 붉은 갈색 흙, 마운드 [사진 2025]
    for name, rgb, kind, over in (("djfieldgrass", "4C6331", "grass", {"DetailAmount": 1.4, "BumpAmount": 1.3, "MacroAmount": 0.32, "MidAmount": 0.25}), ("djfieldin", "4F6833", "grass", {"StripeAmount": 0.05, "CrossAmount": 0.03, "DetailAmount": 1.5, "BumpAmount": 1.4, "StripeFreq": 1 / 4.5}),
                                  ("djfielddirt", "86533A", "dirt", {"DetailAmount": 1.8, "BumpAmount": 1.9, "MacroAmount": 0.30, "MidAmount": 0.36, "MidTiling": 0.21}), ("djfieldmound", "8C5840", "dirt", {"MacroAmount": 0.25, "MidAmount": 0.25})):
        if PARK == "Gwangju":   # [7차 채점] 흙 채도 15% 낮추고, 외야 잔디는 교차 깎기 무늬
            rgb = {"djfielddirt": "86543C", "djfieldmound": "80574A"}.get(name, rgb)   # [사진 2026-10-11] 잔디 색에 견준 붉은 흙과 자줏빛 마운드
            over = {**over, "CrossAmount": 0.085, "StripeAmount": 0.085, "StripeFreq": 1 / 3.5} if name in ("djfieldgrass", "djfieldin") else over
        mi = instance(("gj" + name[2:]) if PARK == "Gwangju" else name, base_world, linear(rgb), kind, **{"Specular": 0.15, "MacroAmount": 0.20, "FarAmount": 0.10, "MidAmount": 0.12, **over})
        if kind == "grass":
            mel.set_material_instance_vector_parameter_value(mi, "Warm", unreal.LinearColor(1.18, 1.05, 0.82, 1))
            mel.set_material_instance_scalar_parameter_value(mi, "PatchAmount", 0.7)
            mel.set_material_instance_vector_parameter_value(mi, "StripeWay", unreal.LinearColor(0.7071, 0.7071, 0, 0) if PARK == "Gwangju" else unreal.LinearColor(0, 1, 0, 0))
            mel.update_material_instance(mi)
            lib.save_loaded_asset(mi)


if PARK == "Gocheok":   # 게임이 까는 판: 인조잔디, 붉은 갈색 흙, 마운드
    for name, rgb, kind, over in (("gcfieldgrass", "4D6A34", "grass", {}), ("gcfieldin", "557338", "grass", {"StripeAmount": 0.04, "StripeFreq": 1 / 4.5}),
                                  ("gcfielddirt", "884A2E", "dirt", {"Specular": 0.12, "Roughness": 0.9, "Tiling": 0.5, "DetailAmount": 2.0, "BumpAmount": 2.4, "MacroAmount": 0.24, "MidAmount": 0.34, "MidTiling": 0.21}), ("gcfieldmound", "8C4F33", "dirt", {"Specular": 0.12, "Roughness": 0.9, "Tiling": 0.5, "DetailAmount": 1.8, "BumpAmount": 2.2, "MacroAmount": 0.18, "MidAmount": 0.24})):
        mi = instance(name, base_world, linear(rgb), kind, **{"Specular": 0.42, "Roughness": 0.52, "MacroAmount": 0.18, "FarAmount": 0.28, "MidAmount": 0.14, "DetailAmount": 0.95, "BumpAmount": 1.5, "Tiling": 0.73, **over})
        if kind == "grass":
            mel.set_material_instance_scalar_parameter_value(mi, "PatchAmount", 0.35)   # 인조잔디는 구름 같은 얼룩이 없다
            mel.set_material_instance_vector_parameter_value(mi, "Warm", unreal.LinearColor(1.08, 1.02, 0.88, 1))
            mel.set_material_instance_vector_parameter_value(mi, "StripeWay", unreal.LinearColor(0, 1, 0, 0))
            mel.update_material_instance(mi)
            lib.save_loaded_asset(mi)


def gocheok_material(key, color):
    """고척스카이돔에만 있는 표면. 값이 따로 없으면 매끈한 페인트"""
    if key in ("gcgrassa", "gcgrassb", "gcgrassm"):
        mi = instance(key, base_world, color, "grass", Specular=0.42, Roughness=0.52, MacroAmount=0.18, FarAmount=0.28, MidAmount=0.14, DetailAmount=0.95, BumpAmount=1.5, Tiling=0.73)
        mel.set_material_instance_scalar_parameter_value(mi, "PatchAmount", 0.35)
        mel.set_material_instance_vector_parameter_value(mi, "Warm", unreal.LinearColor(1.08, 1.02, 0.88, 1))
        mel.update_material_instance(mi)
        lib.save_loaded_asset(mi)
        return mi
    if key in ("gcrake", "gcwear", "gcdry"):   # 갈퀴 자국과 닳은 흙
        return instance(key, base_world, color, "dirt", Specular=0.12, Roughness=0.9, DetailAmount=2.0, BumpAmount=2.4, MacroAmount=0.18, MidAmount=0.30, MidTiling=0.21)
    if key == "gctrack":                  # 고무 알갱이가 섞인 버건디 띠
        return instance(key, base_world, color, "grass", Specular=0.16, Roughness=0.8, MacroAmount=0.20, FarAmount=0.25, MidAmount=0.22, DetailAmount=1.3, BumpAmount=1.6, Tiling=0.6)
    if key in ("gctrack", "gcline") or key.startswith("gcmark") and key != "gcmark":   # 인조잔디와 그 위의 칠
        return instance(key, base_world, color, "grass", Specular=0.12, MacroAmount=0.14, FarAmount=0.2, MidAmount=0.12, DetailAmount=0.7, BumpAmount=0.8)
    if key.startswith("gcmem"):       # 햇빛이 지나오는 천막
        return instance(key, base_mesh, color, "cloth", Glow=0.38, Specular=0.05, Roughness=0.9, DetailAmount=0.8, MacroAmount=0.12, MacroU=0.02, MacroV=0.02)
    if key == "gclamp":      # 지붕의 조명: 화면에서 번질 만큼 밝다
        return instance(key, base_mesh, color, "cloth", Glow=60.0, DetailAmount=0.0, MacroAmount=0.0, FarAmount=0.0)
    if key.startswith("gcboard"):   # 켜진 전광판
        return instance(key, base_mesh, color, "cloth", Glow=1.25, Specular=0.1, DetailAmount=0.08, MacroAmount=0.0, FarAmount=0.0, BumpAmount=0.0)
    if key in ("gcgap", "gcslit"):
        return instance(key, base_mesh, color, "cloth", Glow=0.9 if key == "gcslit" else 0.45, Specular=0.05, DetailAmount=0.1, MacroAmount=0.0)
    if key == "gcseam":
        return instance(key, base_mesh, color, "cloth", Glow=0.30, Specular=0.05, DetailAmount=0.1)
    if key in ("gcpad", "gcpadb"):   # 담장의 비닐 쿠션
        return instance(key, base_mesh, color, "cloth", Roughness=0.55, Specular=0.35, DetailAmount=0.5, MacroAmount=0.12)
    if key in ("gcconc", "gcstep", "gcbeige", "gcwall", "gcstair"):   # 기공과 흐린 얼룩이 남은 콘크리트
        soft = 0.5 if key == "gcwall" else 1.0
        return instance(key, base_mesh, color, "concrete", MacroU=0.11, MacroV=0.03, MacroAmount=0.42 * soft, FarAmount=0.30 * soft, DetailAmount=1.1 * soft, BumpAmount=1.5 * soft, Glow=0.02)
    if key in ("gclouver", "gclouverb", "gcslat", "gcroof", "gcroofb", "gcskin"):   # 지붕과 벽의 골판
        return instance(key, base_mesh, color, "metal", Metallic=0.0, Roughness=0.72, Specular=0.2, MacroU=0.05, MacroV=0.02, MacroAmount=0.30, DetailAmount=0.6, Glow=0.08)
    if key.startswith("gcrd") or key in ("gctruss", "gctrussb", "gcplate", "gcrail"):   # 칠한 강관
        return instance(key, base_mesh, color, "paint", Metallic=0.0, Roughness=0.48, MacroAmount=0.18, DetailAmount=0.5)
    if key in ("gcglass", "gcscreen", "gcblack", "gcdark", "gcwin"):
        return instance(key, base_mesh, color, "paint", Roughness=0.55 if key == "gcglass" else 0.8, Specular=0.2, MacroAmount=0.05, FarAmount=0.05, DetailAmount=0.25, BumpAmount=0.2)
    if key in ("gcburg", "gcmark", "gcred", "gcnavy", "gcblue", "gcyellow", "gcled"):   # 간판과 글자: 조명이 들어온 만큼만 밝다
        return instance(key, base_mesh, color, "paint", Roughness=0.55, MacroAmount=0.10, DetailAmount=0.35, Glow=1.2 if key == "gcled" else 0.06)
    return instance(key, base_mesh, color, "paint")


def landers_material(key, color):
    """랜더스필드에만 있는 표면. 값이 따로 없으면 종류의 기본값"""
    ground = dict(Specular=0.15, MacroAmount=0.20, FarAmount=0.10, MidAmount=0.12)
    if key == "lanclear":
        return instance(key, glass, color, Opacity=0.10)
    if key in ("langrassa", "langrassb", "lantrack", "landrag", "landry", "lanwet", "lanrake", "lantrackb"):
        mi = instance(key, base_world, color, OF[key], **({"DetailAmount": 1.5, "BumpAmount": 1.4} if key.startswith("langrass") else {}), **ground)
        if key.startswith("langrass"):
            mel.set_material_instance_vector_parameter_value(mi, "Warm", unreal.LinearColor(1.12, 1.03, 0.82, 1))
            mel.set_material_instance_scalar_parameter_value(mi, "PatchAmount", 1.3)
            mel.update_material_instance(mi)
            lib.save_loaded_asset(mi)
        return mi
    if key.startswith("lancard"):   # 나뭇잎
        kind = key[7:]
        a, b = {"Broad": ((0.46, 0.52, 0.54), (0.76, 0.75, 0.66)), "Pine": ((0.60, 0.64, 0.68), (0.92, 0.90, 0.80)), "Meta": ((1.00, 1.04, 0.74), (1.36, 1.28, 0.82)), "Bloom": ((0.85, 0.85, 0.85), (1.15, 1.10, 1.10))}[kind]
        mi = instance(key, leaf, unreal.LinearColor(*a, 1))
        mel.set_material_instance_vector_parameter_value(mi, "Other", unreal.LinearColor(*b, 1))
        mel.set_material_instance_vector_parameter_value(mi, "Through", unreal.LinearColor(0.60, 0.70, 0.26, 1))
        for pin, suffix in (("Card", "C"), ("CardN", "N")):
            mel.set_material_instance_texture_parameter_value(mi, pin, tex[f"T_Card{kind}_{suffix}"])
        mel.update_material_instance(mi)
        lib.save_loaded_asset(mi)
        return mi
    if key.startswith("lanrd"):      # 칠한 강관
        return instance(key, base_mesh, color, "paint", Metallic=0.0, Roughness=0.5)
    if key.startswith("lantent") or key == "lanparasol":   # 천: 햇빛이 조금 비쳐 나온다
        return instance(key, base_mesh, color, "cloth", Glow=0.06, Roughness=0.8, Specular=0.2, DetailAmount=0.4)
    if key.startswith("lanmat"):     # 돗자리
        return instance(key, base_mesh, color, "cloth", Tiling=1.5, Specular=0.2, DetailAmount=0.8)
    if key in ("lanstraw", "lanlog"):   # 결이 있는 짚과 나무
        return instance(key, base_mesh, color, "grass", Tiling=1.4, MacroU=0.8, MacroV=0.2, MacroAmount=0.4, DetailAmount=1.3, BumpAmount=1.6, Specular=0.1)
    if key.startswith("lanbark"):
        return instance(key, base_mesh, color, "dirt", Tiling=1.6, MacroU=0.9, MacroV=0.12, MacroAmount=0.5, BumpAmount=1.6, Specular=0.1)
    if key == "lanturf":   # 파울 지역: 무늬 없는 청록색 인조잔디 [사진]
        mi = instance(key, base_world, color, "grass", Specular=0.12, MacroAmount=0.16, FarAmount=0.10, MidAmount=0.12, DetailAmount=0.9, BumpAmount=0.8)
        mel.set_material_instance_vector_parameter_value(mi, "Warm", unreal.LinearColor(1.04, 1.02, 0.97, 1))
        mel.update_material_instance(mi)
        lib.save_loaded_asset(mi)
        return mi
    if key in ("lanturfr", "lanlogo", "lanline", "lanmarka", "lanmarkb", "lanmarkc", "lanmarkd"):   # 인조잔디와 그 위의 칠
        return instance(key, base_world, color, "grass", Specular=0.12, MacroAmount=0.14, FarAmount=0.2, MidAmount=0.14, DetailAmount=0.6, BumpAmount=0.6)
    if key == "lanbronze":   # 영구결번 테: 손때가 탄 청동
        return instance(key, base_mesh, color, "metal", Metallic=0.75, Roughness=0.42, Specular=0.5, MacroAmount=0.3, DetailAmount=0.8)
    if key in ("lanplate", "lannumber"):   # 매끈하게 칠한 판과 숫자
        return instance(key, base_mesh, color, "paint", Roughness=0.38, MacroAmount=0.04, FarAmount=0.0, DetailAmount=0.15, BumpAmount=0.1)
    extra = {}
    if key in ("lanconc", "lanstep", "lanbeige", "lanstad", "lanstadb", "lanpink"):   # 빗물 자국과 기공이 남은 콘크리트
        extra.update(MacroU=0.11, MacroV=0.022, MacroAmount=0.62, FarAmount=0.34, DetailAmount=1.3, BumpAmount=1.7)
    if key in ("lanstad", "lanstadb", "landrum"):   # 멀리 있는 벽은 얼룩이 크게 보이지 않게
        extra.update(MacroAmount=0.24, FarAmount=0.05, DetailAmount=0.45, BumpAmount=0.5)
    if key in ("lanroof", "lanmem", "lanmemb"):   # 막: 하늘이 거울처럼 비치지 않는다
        extra.update(Specular=0.1, Roughness=0.8, DetailAmount=0.3, BumpAmount=0.2)
    if key == "lanunder":   # 막을 지나온 햇빛
        extra.update(Glow=0.30, Specular=0.05, DetailAmount=0.3)
    if key in ("lanwall", "lanapt", "lanaptb", "lanaptc", "lancurb"):
        extra.update(MacroU=0.06, MacroV=0.03, MacroAmount=0.14, FarAmount=0.1, DetailAmount=0.5)
    if key in ("lanasphalt", "lancity", "lanroad", "lanpave", "lanwood2", "lanhill", "lanlawn"):
        extra.update(MacroU=0.02, MacroV=0.02, MacroAmount=0.2, DetailAmount=0.6)
    if key in ("lanconc", "lanbeige", "lanmem", "lanmemb"):   # 그늘에서 되비친 빛
        extra.update(Glow=0.05)
    if key in ("langlass", "langlassb"):   # 하늘이 어렴풋이 비치는 유리
        extra.update(Roughness=0.95, Specular=0.08, Glow=0.05, MacroU=0.002, MacroV=0.002, MacroAmount=0.0, DetailAmount=0.0, FarAmount=0.0, BumpAmount=0.0)
    if key in ("lanblack", "landark", "lanhousing"):   # 얼룩진 반사 없이 고르게 어두운 판
        extra.update(Roughness=0.8, Specular=0.2, MacroU=0.002, MacroV=0.002, MacroAmount=0.05, FarAmount=0.05, DetailAmount=0.2, BumpAmount=0.2)
    if key == "landome":
        extra.update(Metallic=0.0, Roughness=0.45)
    if key in ("lanrail", "lanmast", "lantruss", "lanframer", "lanframeb"):
        extra.update(Metallic=0.0)
    return instance(key, base_mesh, color, OF.get(key, "paint"), **extra)


def suwon_material(key, color):
    """수원KT위즈파크에만 있는 표면. 랜더스필드에서 이어받았다"""
    ground = dict(Specular=0.15, MacroAmount=0.20, FarAmount=0.10, MidAmount=0.12)
    if key == "swclear":
        return instance(key, glass, color, Opacity=0.10)
    if key in ("swgrassa", "swgrassb", "swtrack", "swdrag", "swdry", "swwet", "swrake", "swtrackb"):
        mi = instance(key, base_world, color, OF[key], **({"DetailAmount": 1.5, "BumpAmount": 1.4} if key.startswith("swgrass") else {}), **ground)
        if key.startswith("swgrass"):
            mel.set_material_instance_vector_parameter_value(mi, "Warm", unreal.LinearColor(1.12, 1.03, 0.82, 1))
            mel.set_material_instance_scalar_parameter_value(mi, "PatchAmount", 1.3)
            mel.update_material_instance(mi)
            lib.save_loaded_asset(mi)
        return mi
    if key.startswith("swcard"):   # 나뭇잎
        kind = key[7:]
        a, b = {"Broad": ((0.46, 0.52, 0.54), (0.76, 0.75, 0.66)), "Pine": ((0.60, 0.64, 0.68), (0.92, 0.90, 0.80)), "Meta": ((1.00, 1.04, 0.74), (1.36, 1.28, 0.82)), "Bloom": ((0.85, 0.85, 0.85), (1.15, 1.10, 1.10))}[kind]
        mi = instance(key, leaf, unreal.LinearColor(*a, 1))
        mel.set_material_instance_vector_parameter_value(mi, "Other", unreal.LinearColor(*b, 1))
        mel.set_material_instance_vector_parameter_value(mi, "Through", unreal.LinearColor(0.60, 0.70, 0.26, 1))
        for pin, suffix in (("Card", "C"), ("CardN", "N")):
            mel.set_material_instance_texture_parameter_value(mi, pin, tex[f"T_Card{kind}_{suffix}"])
        mel.update_material_instance(mi)
        lib.save_loaded_asset(mi)
        return mi
    if key.startswith("swrd"):      # 칠한 강관
        return instance(key, base_mesh, color, "paint", Metallic=0.0, Roughness=0.5)
    if key.startswith("swtent") or key == "swparasol":   # 천: 햇빛이 조금 비쳐 나온다
        return instance(key, base_mesh, color, "cloth", Glow=0.06, Roughness=0.8, Specular=0.2, DetailAmount=0.4)
    if key.startswith("swmat"):     # 돗자리
        return instance(key, base_mesh, color, "cloth", Tiling=1.5, Specular=0.2, DetailAmount=0.8)
    if key in ("swstraw", "swlog"):   # 결이 있는 짚과 나무
        return instance(key, base_mesh, color, "grass", Tiling=1.4, MacroU=0.8, MacroV=0.2, MacroAmount=0.4, DetailAmount=1.3, BumpAmount=1.6, Specular=0.1)
    if key.startswith("swbark"):
        return instance(key, base_mesh, color, "dirt", Tiling=1.6, MacroU=0.9, MacroV=0.12, MacroAmount=0.5, BumpAmount=1.6, Specular=0.1)
    if key == "swturf":   # 파울 지역: 무늬 없는 녹색 인조잔디 [사진]
        mi = instance(key, base_world, color, "grass", Specular=0.12, MacroAmount=0.16, FarAmount=0.10, MidAmount=0.12, DetailAmount=0.9, BumpAmount=0.8)
        mel.set_material_instance_vector_parameter_value(mi, "Warm", unreal.LinearColor(1.04, 1.02, 0.97, 1))
        mel.update_material_instance(mi)
        lib.save_loaded_asset(mi)
        return mi
    if key in ("swneon", "swscreen"):   # 밤에 빛나는 화성 장식과 꺼진 화면
        return instance(key, base_mesh, color, "paint", Glow=0.9 if key == "swneon" else 0.0, Roughness=0.6, MacroAmount=0.0, DetailAmount=0.1)
    if key in ("swturfr", "swlogo", "swline", "swmarka", "swmarkb", "swmarkc", "swmarkd", "swkta", "swktb"):   # 인조잔디와 그 위의 칠
        return instance(key, base_world, color, "grass", Specular=0.12, MacroAmount=0.14, FarAmount=0.2, MidAmount=0.14, DetailAmount=0.6, BumpAmount=0.6)
    if key == "swbronze":   # 영구결번 테: 손때가 탄 청동
        return instance(key, base_mesh, color, "metal", Metallic=0.75, Roughness=0.42, Specular=0.5, MacroAmount=0.3, DetailAmount=0.8)
    if key in ("swplate", "swnumber"):   # 매끈하게 칠한 판과 숫자
        return instance(key, base_mesh, color, "paint", Roughness=0.38, MacroAmount=0.04, FarAmount=0.0, DetailAmount=0.15, BumpAmount=0.1)
    extra = {}
    if key in ("swconc", "swstep", "swbeige", "swstad", "swstadb", "swpink"):   # 빗물 자국과 기공이 남은 콘크리트
        extra.update(MacroU=0.11, MacroV=0.022, MacroAmount=0.62, FarAmount=0.34, DetailAmount=1.3, BumpAmount=1.7)
    if key in ("swstad", "swstadb", "swdrum"):   # 멀리 있는 벽은 얼룩이 크게 보이지 않게
        extra.update(MacroAmount=0.24, FarAmount=0.05, DetailAmount=0.45, BumpAmount=0.5)
    if key in ("swlawn", "swteal", "swwood", "swbrick", "swroofb"):
        extra.update(MacroU=0.05, MacroV=0.03, MacroAmount=0.15, DetailAmount=0.6)
    if key in ("swroof", "swmem", "swmemb"):   # 막: 하늘이 거울처럼 비치지 않는다
        extra.update(Specular=0.1, Roughness=0.8, DetailAmount=0.3, BumpAmount=0.2)
    if key == "swunder":   # 막을 지나온 햇빛
        extra.update(Glow=0.30, Specular=0.05, DetailAmount=0.3)
    if key in ("swwall", "swapt", "swaptb", "swaptc", "swaptd", "swcurb"):
        extra.update(MacroU=0.06, MacroV=0.03, MacroAmount=0.14, FarAmount=0.1, DetailAmount=0.5)
    if key in ("swasphalt", "swcity", "swroad", "swpave", "swwood2", "swhill", "swlawn"):
        extra.update(MacroU=0.02, MacroV=0.02, MacroAmount=0.2, DetailAmount=0.6)
    if key in ("swconc", "swbeige", "swmem", "swmemb"):   # 그늘에서 되비친 빛
        extra.update(Glow=0.05)
    if key in ("swglass", "swglassb"):   # 하늘이 어렴풋이 비치는 유리
        extra.update(Roughness=0.95, Specular=0.08, Glow=0.05, MacroU=0.002, MacroV=0.002, MacroAmount=0.0, DetailAmount=0.0, FarAmount=0.0, BumpAmount=0.0)
    if key in ("swblack", "swdark", "swhousing"):   # 얼룩진 반사 없이 고르게 어두운 판
        extra.update(Roughness=0.8, Specular=0.2, MacroU=0.002, MacroV=0.002, MacroAmount=0.05, FarAmount=0.05, DetailAmount=0.2, BumpAmount=0.2)
    if key == "swdome":
        extra.update(Metallic=0.0, Roughness=0.45)
    if key in ("swrail", "swmast", "swtruss", "swframer", "swframeb"):
        extra.update(Metallic=0.0)
    return instance(key, base_mesh, color, OF.get(key, "paint"), **extra)


def daejeon_material(key, color):
    """대전한화생명볼파크에만 있는 표면. 수원에서 이어받았다"""
    dk = "dj" + key[2:]                      # 광주(gj)도 같은 표면 규칙을 쓴다
    ground = dict(Specular=0.15, MacroAmount=0.20, FarAmount=0.10, MidAmount=0.12)
    if dk == "djclear":
        return instance(key, glass, color, Opacity=0.10)
    if dk == "djglasst":   # 정문 큰 유리: 안의 층과 등이 비친다
        return instance(key, glass, color, Opacity=0.28)
    if dk.startswith("djfloat") or dk.startswith("djmane"):   # 비닐 튜브: 윤이 나고 밝다
        return instance(key, base_mesh, color, "paint", Roughness=0.22, Specular=0.7, Glow=0.08, MacroAmount=0.0, FarAmount=0.0, DetailAmount=0.0, BumpAmount=0.0)
    if dk == "djlampw":    # 천장 등·가로등
        return instance(key, base_mesh, color, "paint", Glow=1.2, Roughness=0.6, MacroAmount=0.0, DetailAmount=0.0)
    if dk == "djroomb":    # 유리 너머 안쪽 벽
        return instance(key, base_mesh, color, "paint", Glow=0.2, Roughness=0.8, MacroAmount=0.05, DetailAmount=0.2)
    if dk in ("djgrassa", "djgrassb", "djtrack", "djdrag", "djdry", "djwet", "djrake", "djtrackb", "djpath"):
        mi = instance(key, base_world, color, OF.get(key, OF.get(dk, "paint")), **({"DetailAmount": 1.5, "BumpAmount": 1.4} if dk.startswith("djgrass") else {}), **({"StripeAmount": 0.085, "CrossAmount": 0.085, "StripeFreq": 1 / 3.5} if key == "gjgrassa" else {}), **ground)
        if key == "gjgrassa":   # [사진 2026-10-11] 파울 라인과 나란히 깎은 3.5m 마름모 무늬
            mel.set_material_instance_vector_parameter_value(mi, "StripeWay", unreal.LinearColor(0.7071, 0.7071, 0, 0))
        if dk.startswith("djgrass"):
            mel.set_material_instance_vector_parameter_value(mi, "Warm", unreal.LinearColor(1.12, 1.03, 0.82, 1))
            mel.set_material_instance_scalar_parameter_value(mi, "PatchAmount", 1.3)
            mel.update_material_instance(mi)
            lib.save_loaded_asset(mi)
        return mi
    if dk.startswith("djcard"):   # 나뭇잎
        kind = key[7:]
        a, b = {"Broad": ((0.46, 0.52, 0.54), (0.76, 0.75, 0.66)), "Pine": ((0.60, 0.64, 0.68), (0.92, 0.90, 0.80)), "Meta": ((1.00, 1.04, 0.74), (1.36, 1.28, 0.82)), "Bloom": ((0.85, 0.85, 0.85), (1.15, 1.10, 1.10))}[kind]
        mi = instance(key, leaf, unreal.LinearColor(*a, 1))
        mel.set_material_instance_vector_parameter_value(mi, "Other", unreal.LinearColor(*b, 1))
        mel.set_material_instance_vector_parameter_value(mi, "Through", unreal.LinearColor(0.60, 0.70, 0.26, 1))
        for pin, suffix in (("Card", "C"), ("CardN", "N")):
            mel.set_material_instance_texture_parameter_value(mi, pin, tex[f"T_Card{kind}_{suffix}"])
        mel.update_material_instance(mi)
        lib.save_loaded_asset(mi)
        return mi
    if dk.startswith("djrd"):      # 칠한 강관
        return instance(key, base_mesh, color, "paint", Metallic=0.0, Roughness=0.5)
    if dk.startswith("djtent") or dk == "djparasol":   # 천: 햇빛이 조금 비쳐 나온다
        return instance(key, base_mesh, color, "cloth", Glow=0.06, Roughness=0.8, Specular=0.2, DetailAmount=0.4)
    if dk.startswith("djmat"):     # 돗자리
        return instance(key, base_mesh, color, "cloth", Tiling=1.5, Specular=0.2, DetailAmount=0.8)
    if dk in ("djstraw", "djlog"):   # 결이 있는 짚과 나무
        return instance(key, base_mesh, color, "grass", Tiling=1.4, MacroU=0.8, MacroV=0.2, MacroAmount=0.4, DetailAmount=1.3, BumpAmount=1.6, Specular=0.1)
    if dk.startswith("djbark"):
        return instance(key, base_mesh, color, "dirt", Tiling=1.6, MacroU=0.9, MacroV=0.12, MacroAmount=0.5, BumpAmount=1.6, Specular=0.1)
    if dk == "djturf":   # 파울 지역: 그라운드와 같은 천연잔디 [사진]
        mi = instance(key, base_world, color, "grass", Specular=0.15, MacroAmount=0.32, FarAmount=0.10, MidAmount=0.25, DetailAmount=1.4, BumpAmount=1.3)
        mel.set_material_instance_vector_parameter_value(mi, "Warm", unreal.LinearColor(1.18, 1.05, 0.82, 1))
        mel.update_material_instance(mi)
        lib.save_loaded_asset(mi)
        return mi
    if dk in ("djneon", "djscreen"):   # 밤에 빛나는 화성 장식과 꺼진 화면
        return instance(key, base_mesh, color, "paint", Glow=0.9 if dk == "djneon" else 0.0, Roughness=0.6, MacroAmount=0.0, DetailAmount=0.1)
    if dk in ("djturfr", "djlogo", "djline", "djmarka", "djmarkb", "djmarkc", "djmarkd", "djkta", "djktb"):   # 인조잔디와 그 위의 칠
        return instance(key, base_world, color, "grass", Specular=0.12, MacroAmount=0.14, FarAmount=0.2, MidAmount=0.14, DetailAmount=0.6, BumpAmount=0.6)
    if dk == "djbronze":   # 영구결번 테: 손때가 탄 청동
        return instance(key, base_mesh, color, "metal", Metallic=0.75, Roughness=0.42, Specular=0.5, MacroAmount=0.3, DetailAmount=0.8)
    if dk in ("djplate", "djnumber"):   # 매끈하게 칠한 판과 숫자
        return instance(key, base_mesh, color, "paint", Roughness=0.38, MacroAmount=0.04, FarAmount=0.0, DetailAmount=0.15, BumpAmount=0.1)
    if dk == "djstone":    # 광택 있는 검은 돌 받침
        return instance(key, base_mesh, color, "paint", Roughness=0.12, Specular=0.9, MacroAmount=0.05, DetailAmount=0.15, BumpAmount=0.05)
    if dk == "djnavy2":    # 조형물의 광택 남색 금속
        return instance(key, base_mesh, color, "metal", Metallic=0.6, Roughness=0.2, Specular=0.8, MacroAmount=0.03, DetailAmount=0.1)
    if dk == "djroofs":    # 얇은 은회색 금속 지붕
        return instance(key, base_mesh, color, "metal", Metallic=0.5, Roughness=0.4, Specular=0.6, MacroAmount=0.05, DetailAmount=0.2)
    if dk == "djpool":     # 인피니티 풀의 물: 하늘이 비치고 바람에 찰랑인다
        return instance(key, water, color, Roughness=0.02, Specular=0.8, Glow=0.05, Ripple=0.2)
    if dk == "djtile":     # 수영장 타일
        return instance(key, base_mesh, color, "paint", Roughness=0.25, Specular=0.6, MacroAmount=0.06, DetailAmount=0.6, BumpAmount=0.4)
    if dk == "djgold":     # 금색 타자 조각
        return instance(key, base_mesh, color, "metal", Metallic=0.9, Roughness=0.35, Specular=0.6, MacroAmount=0.05, DetailAmount=0.2)
    if dk in ("djfacade", "djfacadeb"):   # 정문의 짙은 남회색 판과 밝은 줄
        return instance(key, base_mesh, color, "paint", Roughness=0.45, Specular=0.45, MacroAmount=0.08, FarAmount=0.05, DetailAmount=0.3, BumpAmount=0.2)
    if dk == "djglassg":   # 정문 유리: 안이 비쳐 보이게 반사를 줄인다
        return instance(key, base_mesh, color, "paint", Roughness=0.3, Specular=0.4, MacroAmount=0.05, FarAmount=0.0, DetailAmount=0.05, BumpAmount=0.0)
    if dk.startswith("djauto"):   # 차: 광택 칠
        return instance(key, base_mesh, color, "paint", Roughness=0.25, Specular=0.7, MacroAmount=0.05, DetailAmount=0.1)
    if dk == "djdomes":    # 체육관 돔: 청회색 금속 지붕
        return instance(key, base_mesh, color, "metal", Metallic=0.4, Roughness=0.45, Specular=0.5, MacroAmount=0.1, DetailAmount=0.3)
    if dk == "djroom":     # 유리 너머 불 켜진 실내
        return instance(key, base_mesh, color, "paint", Glow=0.35, Roughness=0.8, MacroAmount=0.05, DetailAmount=0.2)
    if dk == "djsilver":   # 스테인리스 독수리와 불꽃 조형물
        return instance(key, base_mesh, color, "metal", Metallic=0.85, Roughness=0.18, Specular=0.6, MacroAmount=0.0, FarAmount=0.0, DetailAmount=0.05, BumpAmount=0.05)
    if dk == "djglassd":   # 몬스터월의 검은 LED 유리
        return instance(key, base_mesh, color, "paint", Roughness=0.06, Specular=1.0, MacroAmount=0.12, FarAmount=0.0, DetailAmount=0.05, BumpAmount=0.0)
    extra = {}
    if dk in ("djcanopy", "djcanopyb", "djsteel2", "djframe"):   # 칠한 철골과 차양
        extra.update(Metallic=0.0, Roughness=0.55, MacroAmount=0.10, DetailAmount=0.3)
    if dk in ("djhill", "djhillb", "djhillc"):   # 먼 산의 숲
        extra.update(Roughness=0.95, Specular=0.04, MacroU=0.013, MacroV=0.011, MacroAmount=0.45, FarAmount=0.3, DetailAmount=1.2, BumpAmount=1.6)
    if dk in ("djconc", "djstep", "djbeige", "djstad", "djstadb", "djpink"):   # 빗물 자국과 기공이 남은 콘크리트
        extra.update(MacroU=0.11, MacroV=0.022, MacroAmount=0.62, FarAmount=0.34, DetailAmount=1.3, BumpAmount=1.7)
    if dk in ("djstad", "djstadb", "djdrum"):   # 멀리 있는 벽은 얼룩이 크게 보이지 않게
        extra.update(MacroAmount=0.24, FarAmount=0.05, DetailAmount=0.45, BumpAmount=0.5)
    if dk in ("djlawn", "djlawnb", "djlawnc", "djteal", "djwood", "djbrick", "djroofb"):
        extra.update(MacroU=0.05, MacroV=0.03, MacroAmount=0.15, DetailAmount=0.6)
    if dk in ("djroof", "djmem", "djmemb"):   # 막: 하늘이 거울처럼 비치지 않는다
        extra.update(Specular=0.1, Roughness=0.8, DetailAmount=0.3, BumpAmount=0.2)
    if dk == "djunder":   # 막을 지나온 햇빛
        extra.update(Glow=0.30, Specular=0.05, DetailAmount=0.3)
    if dk in ("djwall", "djapt", "djaptb", "djaptc", "djaptd", "djcurb"):
        extra.update(MacroU=0.06, MacroV=0.03, MacroAmount=0.14, FarAmount=0.1, DetailAmount=0.5)
    if dk in ("djasphalt", "djcity", "djroad", "djpave", "djwood2", "djlawn", "djlawnb", "djlawnc"):
        extra.update(MacroU=0.02, MacroV=0.02, MacroAmount=0.2, DetailAmount=0.6)
    if dk in ("djconc", "djbeige", "djmem", "djmemb"):   # 그늘에서 되비친 빛
        extra.update(Glow=0.05)
    if dk in ("djglass", "djglassb"):   # 하늘이 어렴풋이 비치는 유리
        extra.update(Roughness=0.95, Specular=0.08, Glow=0.05, MacroU=0.002, MacroV=0.002, MacroAmount=0.0, DetailAmount=0.0, FarAmount=0.0, BumpAmount=0.0)
    if dk in ("djblack", "djdark", "djhousing"):   # 얼룩진 반사 없이 고르게 어두운 판
        extra.update(Roughness=0.8, Specular=0.2, MacroU=0.002, MacroV=0.002, MacroAmount=0.05, FarAmount=0.05, DetailAmount=0.2, BumpAmount=0.2)
    if dk == "djdome":
        extra.update(Metallic=0.0, Roughness=0.45)
    if dk in ("djrail", "djmast", "djtruss", "djframer", "djframeb"):
        extra.update(Metallic=0.0)
    return instance(key, base_mesh, color, OF.get(key, OF.get(dk, "paint")), **extra)


def daegu_material(key, color):
    """대구삼성라이온즈파크에만 있는 표면. 값이 따로 없으면 종류의 기본값"""
    if key == "dgtrack":   # 붉은 워닝트랙
        return instance(key, base_world, color, "dirt", Specular=0.12, MacroAmount=0.22, FarAmount=0.25, MidAmount=0.22, DetailAmount=0.7)
    if key in ("dgchalk", "dgsl", "dgslblue", "dgslgray"):   # 잔디에 칠한 페인트
        return instance(key, base_world, color, "grass", Specular=0.15, MacroAmount=0.12, FarAmount=0.2, MidAmount=0.10, DetailAmount=0.7)
    extra = {}
    if key.startswith("dgcard"):   # 나뭇잎
        kind = key[6:]
        a, b = {"Broad": ((0.44, 0.52, 0.54), (0.98, 0.74, 0.44)), "Pine": ((0.52, 0.58, 0.62), (0.92, 0.88, 0.74))}[kind]   # [위성 사진, dg_top6 채점] 짙은 녹색에서 황갈색까지 나무마다 다르게
        mi = instance(key, leaf, unreal.LinearColor(*a, 1))
        mel.set_material_instance_vector_parameter_value(mi, "Other", unreal.LinearColor(*b, 1))
        mel.set_material_instance_vector_parameter_value(mi, "Through", unreal.LinearColor(0.60, 0.70, 0.26, 1))
        for pin, suffix in (("Card", "C"), ("CardN", "N")):
            mel.set_material_instance_texture_parameter_value(mi, pin, tex[f"T_DaeguCard{kind}_{suffix}"])
        mel.update_material_instance(mi)
        lib.save_loaded_asset(mi)
        return mi
    if key.startswith("dgbark"):
        return instance(key, base_mesh, color, "dirt", Tiling=1.6, MacroU=0.9, MacroV=0.12, MacroAmount=0.5, BumpAmount=1.6, Specular=0.1)
    if key == "dgmural":   # 벽화 사진
        return mural
    if key in ("dgconc", "dgstep", "dgwhite", "dgbeam", "dgwall", "dgfloor"):   # 빗물이 세로로 흐른 자국과 기공이 남은 노출 콘크리트
        extra.update(MacroU=0.11, MacroV=0.022, MacroAmount=0.20, FarAmount=0.14, DetailAmount=0.7, BumpAmount=1.0)
    if key in ("dgskin", "dgskinb", "dgroof"):   # 무광 금속 패널
        extra.update(Metallic=0.0, Specular=0.18, Roughness=0.7, MacroAmount=0.10, DetailAmount=0.35, MacroU=0.03, MacroV=0.02)
    if key in ("dgunder", "dgtruss"):   # 지붕 밑면과 흰 철골: 좌석에서 되비친 빛
        extra.update(Metallic=0.0, Specular=0.1, Glow=0.16, DetailAmount=0.3, MacroAmount=0.10)
    if key in ("dgrail", "dgpipe", "dgledge"):
        extra.update(Metallic=0.0, DetailAmount=0.3)
    if key == "dgnavy":   # 불펜 벽 그림: 그늘에서도 남색이 남게
        extra.update(Glow=0.12)
    if key in ("dgpad", "dgnavy"):   # 담장의 비닐 쿠션
        extra.update(Roughness=0.55, Specular=0.35, DetailAmount=0.4, MacroAmount=0.10)
    if key in ("dgscreen", "dgled"):
        extra.update(Glow=0.25, Specular=0.2, DetailAmount=0.1, MacroAmount=0.0)
    if key in ("dgyellow", "dgpaint", "dgsoft", "dgsign", "dgsignd", "dgband", "dgboard", "dgred", "dgmint", "dggreen"):
        extra.update(DetailAmount=0.35, MacroAmount=0.12, Glow=0.05)
    if key in ("dgpave", "dgroad", "dgbike", "dgpark", "dgcity", "dghill", "dglawn", "dgsoil", "dgmount"):
        extra.update(MacroU=0.02, MacroV=0.02, MacroAmount=0.20, DetailAmount=0.6)
    if key == "dgwater":
        extra.update(Roughness=0.12, Specular=0.5)
    return instance(key, base_mesh, color, OF.get(key, "paint"), **extra)


def sajik_material(key, color):
    """사직야구장에만 있는 표면. 값이 따로 없으면 종류의 기본값"""
    if key == "sajads":   # 광고 그림
        return ads
    if key in ("sajlogo", "sajpaint"):   # 잔디에 칠한 페인트
        return instance(key, base_world, color, "grass", Specular=0.15, MacroAmount=0.12, FarAmount=0.2, MidAmount=0.10, DetailAmount=0.7)
    if key.startswith("sajleaf"):
        return instance(key, leafy, color)
    if key == "sajturf":   # 파울 지역 인조잔디: 푸른 기가 돈다
        return instance(key, base_world, color, "grass", Specular=0.2, MacroAmount=0.20, FarAmount=0.28, MidAmount=0.24, DetailAmount=0.9)
    if key == "sajwarn":   # 외야와 폴대 옆의 갈색 흙 띠
        return instance(key, base_world, color, "dirt", Specular=0.15, MacroAmount=0.25, FarAmount=0.25, MidAmount=0.28, MidTiling=0.17)
    if key == "sajworn":   # 마운드 둘레의 닳은 잔디
        return instance(key, base_world, color, "grass", Specular=0.15, MacroAmount=0.3, FarAmount=0.3, MidAmount=0.4, DetailAmount=1.0)
    extra = {}
    if key in ("sajsign", "sajclock", "sajbeacon", "sajroom"):   # [2026-10-07 사진] 밤에 불이 들어오는 전광판 위 글자와 시계
        extra.update(Glow={"sajsign": 0.55, "sajclock": 0.9, "sajroom": 0.5}.get(key, 3.0), MacroAmount=0.0, DetailAmount=0.1)
    if key in ("sajpool", "sajgym", "sajgymroof", "sajshell", "sajseam"):   # 큰 지붕과 벽: 하늘이 거울처럼 비치지 않는다
        extra.update(Metallic=0.0, Specular=0.2, Roughness=0.75, MacroAmount=0.12)
    if key in ("sajasphalt", "sajcity", "sajwood", "sajfar", "sajclay"):
        extra.update(MacroU=0.02, MacroV=0.02, MacroAmount=0.18, DetailAmount=0.6)
    if key in ("sajwall", "sajrim", "sajdeck", "sajconc", "sajaisle", "sajstep", "sajlime", "sajsoffit", "sajsoffit2", "sajtan", "sajfin", "sajcream", "sajcreamwall", "sajstone", "sajapt", "sajaptb", "sajaptc", "sajcore", "sajbrick"):   # 바닷바람과 빗물 자국이 세로로 남은 벽
        extra.update(MacroU=0.09, MacroV=0.025, MacroAmount=0.22, FarAmount=0.12, DetailAmount=0.55)
    return instance(key, base_mesh, color, OF.get(key, "paint"), **extra)


def changwon_material(key, color):
    """창원NC파크에만 있는 표면. 값이 따로 없으면 종류의 기본값"""
    if key in FACADES:   # 외벽·지붕 그림
        return FACADES[key]
    if key == "cwtrack":   # 담장 앞의 붉은 갈색 흙
        return instance(key, base_world, color, "dirt", Specular=0.15, MacroAmount=0.36, FarAmount=0.3, MidAmount=0.40, MidTiling=0.21, DetailAmount=1.3, BumpAmount=1.3)   # [34차 채점] 약한 얼룩과 결
    if key.startswith("cwdmark"):   # 잔디에 칠한 페인트
        return instance(key, base_world, color, "grass", Specular=0.15, MacroAmount=0.12, FarAmount=0.2, MidAmount=0.10, DetailAmount=0.7)
    if key == "cwnet":   # [26차 채점] 보호망: 막은 투명하고 가는 격자선만
        return instance(key, netmat, color, Opacity=0.38)
    if key in ("cwterrace", "cwturf"):
        return instance(key, base_world, color, "grass", Specular=0.15, MacroAmount=0.25, FarAmount=0.25, MidAmount=0.24, DetailAmount=1.0)
    extra = {}
    if key in ("cwasphalt", "cwcity", "cwwood", "cwfar", "cwclay", "cwplaza", "cwdry", "cwbank", "cwpath", "cwwalk"):
        extra.update(MacroU=0.02, MacroV=0.02, MacroAmount=0.18, DetailAmount=0.6)
    if key in ("cwstep", "cwaisle", "cwconc", "cwslab", "cwsoffit", "cwfloor", "cwfacade", "cwroof", "cwcurb", "cwtan", "cwtand", "cwhotel", "cwdeck", "cwtowerw", "cwtowerd", "cwapt", "cwaptb", "cwaptc", "cwmart", "cwbrick"):   # 새 콘크리트: 빗물 자국이 엷다
        extra.update(MacroU=0.09, MacroV=0.025, MacroAmount=0.18, FarAmount=0.10, DetailAmount=0.55)
    if key in ("cwled", "cwledb", "cwledc", "cwledd", "cwdugled"):     # 켜진 띠 전광판, 더그아웃 지붕 화면
        extra.update(Glow=0.6)
    if key in ("cwwarm", "cwbox", "cwsoffit", "cwpanel", "cwroom", "cwdark"):   # 처마 밑: 관중석에서 되비친 빛
        extra.update(Glow={"cwwarm": 0.30, "cwbox": 0.22, "cwroom": 0.25, "cwdark": 0.1}.get(key, 0.12))
    if key == "cwsea":
        extra.update(Metallic=0.0, Roughness=0.35)
    if key == "cwglass":   # [27차 채점] 유리가 판처럼 보인다: 하늘과 둘레를 더 비춘다
        extra.update(Metallic=0.6, Roughness=0.05)
    return instance(key, base_mesh, color, OF.get(key, "paint"), **extra)


NIGHT_GLOW = dict(nlwarm=0.85, nlsoft=0.42, nlcool=0.75, nlshop=1.1, nlred=10.0, nlsodium=110.0, nlwhite=80.0, nlpool=0.30, nlrim=0.14, nlpole=0.0)
NIGHT_COLORS = "nwinw nwiny nwinc nstreet npoola npoolb npoolc nhead ntail ngate nred".split()
OF.update(dict.fromkeys(NIGHT_COLORS, "paint"), nsteel="metal")


def slot_material(slot):
    key, rgb = re.match(r"(.+)_([0-9A-F]{6})(?:_\d+)?$", slot).groups()
    if key in NIGHT_COLORS:  # 발광 세기는 밤에 LightCity에서 설정
        return instance(key, base_mesh, linear(rgb), OF[key], Specular=0.0, DetailAmount=0.0,
                        MacroAmount=0.0, FarAmount=0.0, BumpAmount=0.0)
    if key in ("parkads", "parkglow", "parkflags"):
        return FACADES[key]
    if PARK == "Jamsil" and key.startswith("jn") and "X" in key:
        key = key.split("X",1)[1]
    if PARK == "Jamsil" and key in ("jsads","jsgrassad","jsflag","jsky"):
        return FACADES[key]
    if re.match("lan(?!e$)", key):
        return landers_material(key, linear(rgb))
    if key.startswith("nl"):   # 구장 밖 밤 불빛 (nightlights.py). 밤에만 불러오는 모형이라 밝기를 여기서 정한다
        glow = NIGHT_GLOW.get(key, 1.5)
        return instance(key, base_mesh, linear(rgb), "paint", Glow=glow, Specular=0.05, Roughness=0.9, MacroAmount=0.0, FarAmount=0.0, DetailAmount=0.0, BumpAmount=0.0)
    if key.startswith("saj"):
        return sajik_material(key, linear(rgb))
    if key.startswith("cw"):
        return changwon_material(key, linear(rgb))
    if key.startswith("dg"):
        return daegu_material(key, linear(rgb))
    if key.startswith("gc"):
        return gocheok_material(key, linear(rgb))
    if key.startswith("sw"):
        return suwon_material(key, linear(rgb))
    if key.startswith("dj") or key.startswith("gj"):
        return daejeon_material(key, linear(rgb))
    if key == "turf":
        return made["Field_Turf"]
    if key.startswith("olykbo"):   # 잔디에 칠한 페인트
        return instance(key, base_world, linear(rgb), "grass", Specular=0.15, MacroAmount=0.12, FarAmount=0.2, MidAmount=0.10, DetailAmount=0.7)
    if key == "olyclear":
        return instance(key, glass, linear(rgb), Opacity=0.07)
    if key in ("clear", "net"):
        return instance(key, glass, linear(rgb), Opacity=0.20 if key == "clear" else 0.10)
    extra = {"InstanceAmount": 0.12} if key == "seat" else {"InstanceAmount": 0.35} if key in ("shirt", "skin", "pants", "hair") else {}
    if key in ("leaf", "tree"):
        extra.update(InstanceAmount=0.28, Specular=0.1)
    if key in ("roof", "olyroof", "olyunder", "olyrim", "olydome"):
        extra.update(Metallic=0.0)
    if key.startswith("olyflag"):   # 깃발 천: 햇빛이 조금 비쳐 나온다
        return instance(key, base_mesh, linear(rgb), "cloth", Glow=0.12, DetailAmount=0.3, FarAmount=0.0, Specular=0.1)
    if key == "olytruss":   # 지붕 밑 흰 철골: 좌석에서 되비친 빛
        extra.update(Glow=0.10)
    if key in ("olywhite", "olyconc", "olystep"):   # 빗물이 세로로 흐른 자국과 기공이 남은 콘크리트
        extra.update(MacroU=0.11, MacroV=0.022, MacroAmount=0.20, FarAmount=0.14, DetailAmount=0.7, BumpAmount=1.0)
    if key in ("olyclub", "olycushion"):   # 포수 뒤 쿠션 의자: 그늘에서도 천의 색이 남게
        extra.update(Glow=0.06, Roughness=0.8, Specular=0.25, DetailAmount=0.5)
    if key == "olyseam":   # 이음매: 그늘에서도 벽보다 조금만 짙게
        extra.update(Glow=0.07, DetailAmount=0.2)
    if key == "olygap":
        extra.update(Glow=0.8)
    if key == "olyunder":   # 지붕 패널을 지나온 햇빛
        extra.update(Glow=0.10)
    if key in ("olyroof", "olydome"):   # 반투명 패널: 하늘이 거울처럼 비치지 않는다
        extra.update(Specular=0.03, Roughness=0.95)
    if key in ("road", "olyasphalt", "olycity", "olypave", "olywood", "hill", "lawn", "turf", "paving", "curb"):
        extra.update(MacroU=0.02, MacroV=0.02, MacroAmount=0.15, DetailAmount=0.6)
    if key in ("concrete", "step", "white", "olyslab", "olyrib", "olywall", "olypaveb", "olydeck"):
        extra.update(MacroU=0.06, MacroV=0.035, MacroAmount=0.14, FarAmount=0.12, DetailAmount=0.55)
    return instance(key, base_mesh, linear(rgb), OF.get(key, "paint"), **extra)


# --- 모형 ---
fbx = sorted(f for f in os.listdir(SRC) if f.endswith(".fbx"))
bring(fbx, f"{ROOT}/{PARK}")
meshes = {}
for path in lib.list_assets(f"{ROOT}/{PARK}", recursive=True, include_folder=False):
    a = lib.load_asset(path)
    if isinstance(a, unreal.StaticMesh):
        meshes[a.get_name()] = a
    else:
        unreal.log(f"KBU other {path} {type(a).__name__}")
sub = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem)
for n, m in meshes.items():
    sub.remove_collisions(m)
    nanite = m.get_editor_property("nanite_settings")   # 켜 두면 Nanite 를 못 쓰는 기기에서 벽과 기둥이 뭉개진다
    nanite.set_editor_property("enabled", False)
    m.set_editor_property("nanite_settings", nanite)
    slots = []
    for s in m.static_materials:   # 하나씩 바꾸면 그때마다 모형을 다시 만들어 오래 걸린다. 한 번에 바꾼다
        t = unreal.StaticMaterial()
        t.set_editor_property("material_interface", slot_material(str(s.material_slot_name)))
        t.set_editor_property("material_slot_name", s.material_slot_name)
        slots.append(t)
    m.set_editor_property("static_materials", slots)
    b = m.get_bounding_box()
    unreal.log(f"KBU mesh {n} slots {[str(s.material_slot_name) for s in m.static_materials]} min {b.min} max {b.max}")
for n, m in meshes.items():
    if "_LOD" in n:
        continue
    lods = [k for k in (f"{n}_LOD1", f"{n}_LOD2", f"{n}_LOD3") if k in meshes]
    for i, k in enumerate(lods):
        assert sub.set_lod_from_static_mesh(m, i + 1, meshes[k], 0, True) >= 0
    if lods:
        sub.set_lod_screen_sizes(m, ([1.0, 0.16, 0.06, 0.028] if PARK in ("Landers", "Daegu") else [1.0, 0.10, 0.035] if n.startswith("SM_SajTree") else [1.0, 0.025] if n.startswith("SM_SajCar") else [1.0, 0.055, 0.016])[:len(lods) + 1])
    lib.save_loaded_asset(m)
    unreal.log(f"KBU lods {n} {sub.get_lod_count(m)} slots {len(m.static_materials)}")
for n, m in meshes.items():
    if "_LOD" in n:
        lib.delete_asset(m.get_path_name())
unreal.log("KBU import done")
