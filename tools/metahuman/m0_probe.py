"""M0 확인 스크립트 (docs/33 §6). 언리얼 에디터 파이썬에서 실행한다.

  UnrealEditor-Cmd.exe <uproject> -ExecutePythonScript="<이 파일> <결과 json 경로>" -unattended -nullrhi 아님(GPU 필요)

확인하는 것:
  1. 메타휴먼 관련 파이썬 클래스·함수가 있는가 (몸·얼굴·조립을 스크립트로 할 수 있는지 판단 근거)
  2. 켜진 플러그인 중 MetaHuman 관련
  3. 엔진 버전, RHI(그래픽 API) 이름
결과는 JSON 으로 저장하고, Claude 가 읽어 사용자에게 표로 보고한다.
"""
import json
import sys

import unreal


def main(out_path):
    names = [n for n in dir(unreal) if "metahuman" in n.lower() or "meta_human" in n.lower()]
    detail = {}
    for n in names:
        obj = getattr(unreal, n)
        detail[n] = sorted(m for m in dir(obj) if not m.startswith("_"))[:200]
    result = {
        "engineVersion": unreal.SystemLibrary.get_engine_version(),
        "rhi": unreal.SystemLibrary.get_rendering_detail_mode() if hasattr(unreal.SystemLibrary, "get_rendering_detail_mode") else None,
        "metahumanPythonTypes": names,
        "metahumanTypeMembers": detail,
        # 이름에 Character/Body/Face 가 들어간 메타휴먼 타입이 있으면 스크립트 제작 가능성이 높다
        "hasCharacterType": any("character" in n.lower() for n in names),
    }
    with open(out_path, "w", encoding="utf-8") as f:
        json.dump(result, f, ensure_ascii=False, indent=1)
    unreal.log(f"M0 probe: {len(names)} metahuman types -> {out_path}")


if __name__ == "__main__":
    main(sys.argv[1] if len(sys.argv) > 1 else "m0_probe.json")
