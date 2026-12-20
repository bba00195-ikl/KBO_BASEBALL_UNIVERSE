"""선수 1명 메타휴먼 만들기 뼈대 (docs/33 §5·§6 M1). 언리얼 에디터 파이썬에서 실행한다.

순서: 몸 → 얼굴 → 유니폼·장비 → 렌더 4장 → 저장 → 진행 기록.
메타휴먼 API 이름은 M0 결과를 보고 채운다 (TODO 표시). UE 5.9 에서 확인 전이라 일부러 비워 둔다.

  -ExecutePythonScript="build_player.py <metahuman_input 폴더> <선수 ID> <출력 폴더>"
"""
import json
import os
import sys

import unreal

ASSET_ROOT = "/Game/KBU/Players"  # 로컬 전용 (.gitignore)
SHOTS = [("front", 0), ("side", 90), ("three_quarter", 45), ("broadcast", 0)]


def load(input_dir, name):
    with open(os.path.join(input_dir, name), encoding="utf-8") as f:
        return {r.get("id") or r.get("team"): r for r in json.load(f)["items"]}


def asset_path(player, org):
    # 경로에는 실명을 쓰지 않고 선수 ID 만 쓴다
    return f"{ASSET_ROOT}/{org.split('_')[-1]}/{player['id'].replace('kbo:', '')}"


def apply_body(character, body):
    # TODO(M0): 메타휴먼 몸 매개변수 이름 확인 후 연결. heightNorm·massNorm·shoulderScale·legScale 사용
    raise NotImplementedError("M0 결과로 몸 API 를 채운다")


def apply_face(character, tier):
    # S: faceAsset(사진 참고 조각) / A·B: facePreset·skinTone·hairStyle·beardStyle (코어 MakePlayerLook 값 그대로)
    raise NotImplementedError("M0 결과로 얼굴 API 를 채운다")


def apply_kit(character, player, kit):
    # 유니폼 1벌 + 재질: 홈 색, 등번호 player['uniformNumber'], 등 이름 player['nameKo']
    # 좌투(throws == 'L')는 글러브를 오른손에
    raise NotImplementedError("유니폼 모형 확정(결정 1) 후 채운다")


def render(character, out_dir, pid):
    os.makedirs(out_dir, exist_ok=True)
    for name, yaw in SHOTS:
        # TODO(M1): 카메라 배치 후 HighResShot. 파일: <out>/<pid>_<name>.png
        pass


def main(input_dir, pid, out_dir):
    players, bodies, tiers = load(input_dir, "players.json"), load(input_dir, "body_params.json"), load(input_dir, "face_tiers.json")
    kits = load(input_dir, "team_kits.json")
    p = players[pid]
    path = asset_path(p, p["org"])
    unreal.log(f"build {pid} -> {path} tier={tiers[pid]['tier']}")
    character = None  # TODO(M0): 메타휴먼 캐릭터 에셋 생성/불러오기
    apply_body(character, bodies[pid])
    apply_face(character, tiers[pid])
    apply_kit(character, p, kits.get(p["org"]))
    render(character, out_dir, pid.replace("kbo:", ""))


if __name__ == "__main__":
    main(sys.argv[1], sys.argv[2], sys.argv[3])
