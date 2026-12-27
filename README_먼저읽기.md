# 내 PC로 옮기기 (2026-12-20)

1. 저장소 받기
   git clone https://github.com/bba00195-ikl/KBO_BASEBALL_UNIVERSE.git C:\KBO_BASEBALL_UNIVERSE
2. 이 zip을 C:\KBO_BASEBALL_UNIVERSE 에 그대로 풀기 (같은 이름 파일은 덮어쓰기)
   - 구장 마크·로고·마네킹 (저장소에 없는 로컬 전용 파일)
   - 아직 커밋 안 한 새 작업: docs/33 (공통 몸 + 사진 얼굴 설계), tools/metahuman/, 입력 자료 도구, 커밋 검사 등
   - out/metahuman_input/ (선수 1,160명 몸·얼굴 값, S등급 사진 103장)
3. 커밋 검사 켜기: git config core.hooksPath tools/git-hooks
4. 나머지 순서는 out/metahuman_transfer/PC_SETUP.md
5. PC의 Claude Code 첫 메시지: out/metahuman_transfer/METAHUMAN_PROMPT.md 내용

선수 모델 (docs/33, 2026-12-22 방향 고침): 공통 몸 1개 + 선수별 숫자 5개(키·어깨·팔·통통·근육) + 사진 얼굴. 얼굴은 MediaPipe 기준점 → 메타휴먼 머리 맞추기 → 눈매 손질 → 공통 머리 셰이프 키. 사진 없는 선수는 프리셋 머리 섞기.
주의: 사진·로고·out 폴더·photos_bald·heads 는 공개 저장소에 올리면 안 된다.