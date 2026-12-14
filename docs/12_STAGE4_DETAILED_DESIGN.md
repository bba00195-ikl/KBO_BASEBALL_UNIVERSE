# 12. STAGE 4 DETAILED DESIGN — 4단계(경기 시뮬레이션) 상세 설계

> 문서 버전: v0.1 (3단계 산출물, 승인 대기)
> 관련 문서: 06(시뮬레이션 설계), 07(데이터), 08(기술 구조), 09 §3(4단계 작업 계획), 13(코딩 규약)
> 이 문서가 승인되면 4단계 구현을 시작한다. 이 문서의 함수 시그니처는 **설계 표기**이며 구현 시 세부 조정될 수 있다 (구조 변경 시 문서 개정).

---

## 1. 4단계 목표 요약

가상 10구단 데이터 팩으로 **투구 단위 자동 경기**와 **시즌 배치 시뮬레이션**을 헤드리스로 실행하고, 리그 평균 지표를 KBO 기준에 맞게 보정한다. 완료 조건은 09 §3.4.

---

## 2. 기술 선택 확정 (08 D1~D8 세부)

| 항목 | 선택 | 근거 |
|---|---|---|
| 언어 | C++20 | D1 |
| 컴파일러 | MSVC (Visual Studio 2022 Build Tools, v143) | UE5 Windows 빌드와 동일 계열 |
| 빌드 | CMake 3.28+ / Ninja, CMakePresets.json (Debug, Release, RelWithDebInfo) | D3 |
| 예외·RTTI | 코어 라이브러리 `/EHs-c- /GR-` (예외·RTTI 끔). 테스트 실행 파일은 테스트 프레임워크를 위해 별도 설정 가능 | D4 |
| 부동소수점 | `/fp:precise`, 축약(FMA) 금지, `/fp:fast` 금지. 판정 경로의 초월 함수(exp, log, pow, sin, cos, atan2)는 **자체 결정론 수학 모듈(`kbu::detmath`)** 사용 — 표준 라이브러리 구현은 플랫폼마다 결과가 다름 | R1 대응 |
| 난수 | xoshiro256** + SplitMix64 시드 파생, 분포 함수 자체 구현 (`std::*_distribution` 사용 금지) | D7 |
| JSON | **yyjson** (MIT, C, 예외 없음, 빠름) | 예외 미사용 규약과 호환. nlohmann/json은 예외 기반이라 제외 |
| 테스트 | **GoogleTest** (`GTEST_HAS_EXCEPTIONS=0`로 코어와 같은 설정 가능) | D6 |
| 외부 라이브러리 관리 | CMake FetchContent + **버전 태그 고정** (yyjson, GoogleTest). 첫 빌드 때 GitHub에서 내려받아 캐시 | 단순, 재현 가능 |
| 세이브 DB | 4단계 미사용 (SQLite는 5단계) — 4단계 결과는 JSON/CSV 파일 출력 | 09 §3.2 |
| 보조 도구 | Python 3.12 (테스트 팩 생성, 보정 리포트, 그래프) | D8 |

---

## 3. 저장소 구조와 빌드 타깃

```
C:\KBO_BASEBALL_UNIVERSE\
 ├─ CMakeLists.txt, CMakePresets.json, .gitignore, .gitattributes, .clang-format
 ├─ docs/
 ├─ core/
 │   ├─ include/kbu/<모듈>/*.hpp     공개 헤더
 │   └─ src/<모듈>/*.cpp
 ├─ tools/cli/                         kbu.exe
 ├─ tools/datapack/                    Python: 테스트 팩 생성·검증
 ├─ tools/calibration/                 Python: 보정 리포트·파라미터 탐색
 ├─ data/schemas/                      JSON Schema
 ├─ data/packs/test_league/            가상 10구단 팩 (생성 결과, Git 관리)
 ├─ data/calibration/                  보정 목표 지표 (KBO 리그 집계)
 ├─ tests/unit/, tests/rules/, tests/integration/, tests/regression/
 └─ out/                               빌드·실행 산출물 (Git 제외)
```

| CMake 타깃 | 종류 | 내용 |
|---|---|---|
| `kbu_core` | 정적 라이브러리 | 모든 코어 모듈. 외부 의존: yyjson |
| `kbu_cli` | 실행 파일 (`kbu.exe`) | 헤드리스 실행기 |
| `kbu_tests` | 실행 파일 | GoogleTest 단위·규칙·통합 테스트 (`ctest`로 실행) |
| `kbu_bench` | 실행 파일 | 성능 측정 (06 §8) |

---

## 4. 코어 모듈 설계

네임스페이스 `kbu::<모듈>`. 의존 방향은 위에서 아래로만 허용 (순환 금지).

```
api ─► season_lite ─► match ─► rules ─► domain ─► data ─► base
                        │                  ▲
                        └─► stats ─────────┘
              random, detmath (base 계층, 모두가 사용 가능)
```

### 4.1 base — 공통 기반

| 구성 | 설명 |
|---|---|
| `Result<T>` / `Error` | 예외 대신 쓰는 반환 타입. `Error{code, message}`. 실패 가능한 모든 함수는 `Result` 반환 |
| `KBU_ASSERT(cond)` | 불변식 검사. 디버그·릴리스 모두 활성(실패 시 메시지 후 중단) — 시뮬레이션 버그를 조용히 넘기지 않기 위함 |
| 강타입 ID | `PlayerId`, `TeamId`, `StadiumId`, `GameId` — 내부는 `uint32_t` 조밀 인덱스. 데이터 팩의 문자열 ID ↔ 내부 ID 매핑 테이블 보관 (07 §2.2) |
| 단위 | 길이 cm(`double`), 속도 km/h, 시간 ms(`int64`), 각도 도(degree). 타입 별칭으로 표기 |
| 좌표계 | 원점 = 홈플레이트 뒤쪽 꼭짓점. +x = 포수 시점 오른쪽(1루 방향), +y = 투수 방향(중견수), +z = 위. 투구 위치는 홈플레이트 평면의 (x, z) |

### 4.2 random — 결정론적 난수

| 구성 | 설명 |
|---|---|
| `Rng` | xoshiro256**. `NextU64()`, `NextDouble01()`(53비트), `NextBelow(n)`(편향 없는 정수) |
| 분포 | `Normal(mean, sd)`(Box-Muller, detmath 사용), `Bernoulli(p)`, `Categorical(weights)`, `TruncNormal` |
| 시드 파생 | `DeriveSeed(parentSeed, label)` = SplitMix64(parent ⊕ 문자열 해시(FNV-1a 64)) |
| 스트림 | `enum class Stream { Pitch, Swing, BattedBall, Fielding, Running, AI, Injury, Weather }` — 경기마다 스트림별 `Rng` 생성 (06 §2.2) |

### 4.3 detmath — 결정론 수학

`Exp`, `Log`, `Pow`, `Sqrt`(IEEE 정확, 표준 사용 가능), `Sin`, `Cos`, `Atan2`, `Logit`, `Sigmoid`. 다항식·범위 축소 기반 자체 구현. 테스트: 표준 함수 대비 상대 오차 1e-12 이하 + **고정 입력에 대한 비트 단위 기대값 테스트**(플랫폼 간 동일성 보장).

### 4.4 data — 데이터 팩 로딩

| 구성 | 설명 |
|---|---|
| `PackLoader` | `Result<LoadedPack> Load(path)` — manifest 확인 → 스키마 버전 확인 → 각 파일 파싱 → 참조 무결성 검사 |
| 검증 | JSON Schema 검사는 Python 도구(`tools/datapack/validate.py`)가 담당하고, 코어 로더는 필수 필드·범위·참조만 검사(실패 시 파일·필드 경로를 담은 Error) |
| `LoadedPack` | 도메인 객체 배열 + ID 매핑 + RuleSet + 보정 파라미터 |

### 4.5 domain — 도메인 모델 (4단계 범위)

| 타입 | 4단계 필드 (07 §3의 부분집합) |
|---|---|
| `Player` | id, 이름, 생년월일, throws/bats, 키, 체중, 포지션 숙련도, 타자·투수 세부 능력치(`AttrId` 인덱스 고정 배열), 구종 목록, 성향, 상태치(stamina/fatigue/form) |
| `AttrId` | 03 §2의 세부 능력치 전체를 하나의 `enum class`로 정의 — 배열 인덱스로 사용 |
| `PitchArsenal` | 구종별 {type, proficiency, veloRatio, movement(x,z)} |
| `Team` | id, 이름, 홈구장, 로스터(선수 ID 목록), 감독 성향 |
| `Stadium` | id, 펜스 프로파일(각도별 거리·높이 다점), 파울 지역 계수, 표면, 지붕, 기후 프로파일 |

### 4.6 rules — 규정 해석

| 구성 | 설명 |
|---|---|
| `RuleSet` | JSON에서 읽은 **타입이 정해진 구조체** (모듈별 하위 구조체: `GameRules`, `AbsRules`, `PitchClockRules`, `RosterRulesLite`). 각 값에 `assumed` 플래그 |
| 상속 해석 | `base` → `season` → `override` 병합 후 확정 RuleSet 생성 (05 §1.1) |
| `AbsJudge` | `bool IsStrike(PitchPath, batterHeightCm, const AbsRules&)` — 결정론 (05 §8.2) |
| `PitchClock` | 상태 추적·위반 판정 (이탈 제한 활성 여부는 RuleSet) |
| `GameRules` 판정 | 연장 상한, 무승부, 콜드, DH, 재출전 금지 등 |

### 4.7 match — 경기 엔진 (06 §2 구현 구조)

| 구성 | 책임 |
|---|---|
| `GameState` | 이닝·초말·아웃·카운트·주자(베이스별 PlayerId)·점수·라인업(타순·수비 위치)·투수·교체 이력·피치클락 상태·타석 내 투구 시퀀스 |
| `MatchEngine` | 06 §2.1의 12단계 투구 처리 루프. `Step()` = 다음 결정 요청까지 진행, `RunToEnd()` = 자동 진행 |
| `RulesModule` | 결과를 상태에 적용: 카운트, 아웃, 진루, 득점, 이닝 전환, 경기 종료 판정, 특수 규칙(06 §4.2.1) |
| `Scorer` | 공식 기록 분류: 안타·실책·야수선택·희생, 타점, 자책점(실책 이닝 재구성), 승·패·세이브·홀드 |
| 결정 타입 | `PitchDecision`, `SwingDecision`, `ManagerCommand`, `FieldingDecision`, `RunnerDecision` (02 §2.2, §3.2) |
| `IDecisionProvider` | 결정 주체 인터페이스. 4단계 구현: `AiPitcher`, `AiBatter`, `AiManager`, `AiFielder`, `AiRunner` |
| 판정기 인터페이스 | `IPitchResolver`, `ISwingResolver`, `IBattedBallResolver`, `IFieldingResolver`, `IRunningResolver` |
| 판정기 구현 | `Statistical*Resolver` (실제 모델) + `Scripted*Resolver` (테스트용: 결과를 미리 지정 — 규칙 검증 전용) |
| `IEventSink` | `void OnEvent(const GameEvent&)`. 구현: 박스스코어 집계기, 텍스트 로그 작성기, JSONL 이벤트 기록기, 정합성 검사기 |

**결정 요청 흐름 (6단계 직접 플레이 대비)**: `MatchEngine::Step()`은 사람 입력이 필요한 지점에서 `DecisionRequest{kind, context}`를 반환한다. 4단계에서는 모든 제공자가 AI이므로 `RunToEnd()`가 내부에서 즉시 응답한다. 이 구조를 4단계부터 쓰므로 6단계에서 엔진을 바꾸지 않는다.

### 4.8 stats — 기록

| 구성 | 설명 |
|---|---|
| `BoxScoreBuilder` | 이벤트 → 박스스코어 (07 §4.2) |
| `StatLine` | 타자·투수·수비 기본 기록 (06 §6.2 기본 항목) + 파생 지표 계산 함수 |
| `SeasonAggregator` | 경기 박스스코어 → 시즌 합계 (리그·팀·선수) |
| `ConsistencyChecker` | 06 §6.3 정합성 검사. **모든 시뮬레이션 경기에 자동 적용**, 실패 시 오류 + 재현 정보(시드, 경기 ID) 출력 |

### 4.9 season_lite — 보정용 간이 시즌

- 라운드로빈 일정 생성 (팀당 144경기, 상대별 16경기, 홈/원정 균형)
- 날짜별 진행, 선발 로테이션(5인), 불펜 피로 일 단위 회복
- 승률 순위만 계산 (동률 처리·포스트시즌은 5단계)
- 같은 날짜 경기 병렬 실행 옵션 (결과 병합은 경기 ID 순서, 06 §8)

### 4.10 api — 4단계 외부 진입점

`SimulateGame(pack, homeTeam, awayTeam, seed, sinks)`, `SimulateSeason(pack, seed, options)`, `RunBatch(pack, seasons, seed, threads)`. 5단계에서 유니버스 API로 확장.

---

## 5. 경기 이벤트 스키마 (4단계 확정분)

모든 이벤트 공통 필드: `gameId, seq, type, inning, half, outs, balls, strikes, bases[3], scoreHome, scoreAway`.

| 이벤트 | 추가 필드 |
|---|---|
| `GameStart` | 팀, 구장, 날짜, 시드, RuleSet ID, 날씨(기온, 풍향·풍속) |
| `LineupSet` | 팀, 타순(선수·수비 위치), 선발 투수 |
| `PitchThrown` | 투수, 타자, 구종, 목표 위치(x,z), 실제 위치(x,z), 구속, 무브먼트, 실투 여부, 투구 강도 |
| `PitchResult` | 결과: 볼 / 헛스윙 / 루킹 스트라이크 / 파울 / 인플레이 / 사구, ABS 판정 근거(존 상하단 cm) |
| `BattedBall` | 타구 속도, 발사각, 방향각, 타구 유형, 낙구 지점(x,y), 체공 시간 |
| `FieldingPlay` | 수비수, 포구 결과(성공·실책·미포구), 난이도 |
| `Throw` | 송구자, 대상 베이스, 결과(정상·악송구) |
| `RunnerAdvance` | 주자, 출발·도착 베이스, 사유(타구, 도루, 폭투, 보크, 실책 등) |
| `Out` / `Run` | 대상 선수, 아웃 방식 / 득점 주자, 타점 인정, 자책 여부 |
| `PlateAppearanceEnd` | 타자, 투수, 결과 분류(공식 기록 코드) |
| `Substitution` | 교체 유형(투수·대타·대주자·대수비), 나간 선수·들어온 선수, 위치 |
| `StolenBaseAttempt`, `PickoffAttempt`, `PitchClockViolation`, `MoundVisit`, `Injury` | 각 상세 |
| `GameEnd` | 최종 점수, 이닝 수, 승·패·세이브 투수, 경기 시간(추정) |

직렬화: JSONL(1줄 1이벤트). 5단계에서 SQLite 테이블로 옮긴다.

---

## 6. 데이터 팩 최소 스키마 (4단계)

```
data/packs/test_league/
 ├─ manifest.json        { packId, version, schemaVersion, name, license: "fictional" }
 ├─ rulesets.json        [ KBO_BASE, KBO_2026 (game/abs/pitch_clock/roster_lite 모듈만) ]
 ├─ definitions.json     구종 정의, 포지션, AttrId 목록
 ├─ stadiums.json        가상 구장 10개 (치수 다양화: 좌우 95~100m, 중앙 118~125m, 펜스 높이 2.5~6m)
 ├─ teams.json           가상 10구단 (이름, 홈구장, 감독 성향)
 ├─ players.json         구단당 28명 (선발 5, 불펜 8, 포수 2, 내야 7, 외야 6)
 └─ calibration.json     리그 환경 프로필 + 모델 계수 (06 §3.1)
```

예시 (players.json 한 항목, 설계 표기):

```json
{
  "id": "test:player_0001",
  "nameKo": "가상선수",
  "birthDate": "1998-04-12",
  "throws": "R", "bats": "L",
  "heightCm": 182, "weightKg": 85,
  "positions": { "SS": 72, "2B": 60, "3B": 55 },
  "batting":  { "CON_L": 58, "CON_R": 63, "POW_L": 41, "POW_R": 45, "EYE": 55, "DIS": 50,
                "SPD": 66, "BRS": 60, "STL": 62, "FLD_RANGE": 70, "FLD_HANDS": 65, "FLD_REACT": 68,
                "ARM_STR": 64, "ARM_ACC": 60, "BNT": 55, "LAU": 45, "PUL": 52 },
  "pitching": null,
  "tendencies": { "tempo": 0.5 }
}
```

- `pitching: null`은 4단계 편의 표기다. 07 §3.1 원칙(이도류 대비 투수·타자 능력치 동시 보유)에 따라 5단계 스키마에서는 "미설정 = 기본 하위값"으로 바꾼다.

### 6.1 테스트 팩 생성기 (`tools/datapack/gen_test_league.py`)

- 시드 고정 생성 (같은 시드 = 같은 팩)
- 능력치: 1군 평균 50, 표준편차 약 12, 1~100 범위 자르기. 포지션별 특성(포수 BLK·POP, 유격수 범위, 1루수 파워 경향 등) 반영
- 이름: 한글 음절 조합 생성기 (실존 선수와 무관한 가상 이름)
- 팀 간 전력 편차: 의도적으로 소폭 차이를 둬 시즌 순위 분산 확인

---

## 7. 보정 설계 (작업 4-11)

| 구성 | 설명 |
|---|---|
| 목표 지표 파일 | `data/calibration/kbo_targets_2025.json` (2026 시즌 리그 집계가 확보되면 2026으로 교체) — 리그 단위 집계만 (Q27). 출처 URL 기록 |
| 보정 대상 계수 | `calibration.json`의 모델 계수: 스윙률(존 안·밖), 컨택률, 파울률, 타구 속도·발사각 분포 모수, 수비 포구 곡선, 주루 시도 임계값 등 |
| 리포트 | `kbu.exe batch --seasons 100` → 리그 지표 CSV → `tools/calibration/report.py`가 목표 대비 오차 표·그래프 생성 |
| 탐색 | 좌표 하강/소규모 그리드 탐색 스크립트 (자동 수정은 제안값만 생성, 적용은 커밋으로 기록) |
| 순서 | ① 스윙·컨택(K%, BB%) → ② 타구 질(BABIP, ISO, HR%) → ③ 수비·주루(실책, 병살, 도루) → ④ 경기 운영(투구 수, 경기 시간) |

---

## 8. CLI 명세 (`kbu.exe`)

| 명령 | 설명 |
|---|---|
| `kbu game --pack <dir> --home <teamId> --away <teamId> --seed <n> [--log text\|jsonl] [--out <file>]` | 단일 경기. 텍스트 투구 로그(개발용, Q28) 또는 이벤트 JSONL |
| `kbu season --pack <dir> --seed <n> [--threads <k>] --out <dir>` | 정규시즌 1회 → 순위, 리그 지표, 개인 기록 CSV |
| `kbu batch --pack <dir> --seasons <N> --seed <n> --threads <k> --out <dir>` | 보정용 대량 시뮬레이션 |
| `kbu verify --pack <dir>` | 데이터 팩 로드·무결성 검사 |
| `kbu hash --pack <dir> --seed <n> --games <N>` | 결정론 확인용 결과 해시 출력 |
| `kbu bench --pack <dir>` | 성능 측정 |

종료 코드: 0 성공 / 1 입력 오류 / 2 정합성 검사 실패 / 3 내부 오류.

---

## 9. 테스트 설계

| 분류 | 위치 | 내용 | 규모 목표 |
|---|---|---|---|
| 단위 | `tests/unit` | random, detmath, ABS, 피치클락, 로더, 분포 | 모듈별 |
| 규칙 케이스 | `tests/rules` | Scripted 판정기로 상황 재현: 06 §4.2.1 전 항목 + 기록 판정(자책점, 승리 투수 등) | 200개 이상 |
| 통합 | `tests/integration` | 경기 1,000개 무오류 + 정합성, 시즌 1회 | 매 빌드 |
| 결정론 회귀 | `tests/regression` | 고정 시드 경기 50개의 이벤트 해시를 기준값과 비교. 모델 의도 변경 시 기준값 갱신 커밋에 사유 기록 | 매 빌드 |
| 장시간 | `ctest -L long` | 10,000경기, 능력치 반응성(06 §9.2), 보정 회귀 | 단계 완료 시·수동 |

---

## 10. 4단계 마일스톤과 중간 보고

| 마일스톤 | 포함 작업 (09 §3.3) | 확인 내용 | 보고 |
|---|---|---|---|
| M1 규칙 엔진 | 4-1 ~ 4-6 | 규칙 케이스 테스트 전부 통과, ABS·피치클락 동작 | 중간 보고 |
| M2 시뮬레이션 동작 | 4-7 ~ 4-10 | 1,000경기 무오류, 결정론 해시 일치, 텍스트 로그 확인 가능 | 중간 보고 (샘플 경기 로그 첨부) |
| M3 보정·완료 | 4-11 ~ 4-13 | 09 §3.4 완료 조건 | 완료 보고 → 사용자 승인 |

---

## 11. 남은 준비 사항 (4단계 시작 전)

| 항목 | 상태 |
|---|---|
| 개발 도구 설치 (Git, CMake, Ninja, Python, VS Build Tools) | 3단계 작업 3-3 |
| Git 저장소 초기화 | 3단계 작업 3-3 (로컬). 원격 저장소(GitHub private)는 사용자가 계정·저장소 생성 후 연결 (Q33) |
| KBO 리그 집계 지표 확보 (보정 목표) | 4단계 작업 4-11 직전, 공개 기록으로 수집 |

---

## 12. 구현 메모 (4단계 진행 중 기록)

### 12.1 M1에서 확정한 구현 결정

| 항목 | 결정 |
|---|---|
| RuleSet 키 | 데이터는 평면 키(`game.maxInnings` 등), 코어는 타입 구조체로 바인딩. 알 수 없는 키·누락 키·범위 오류는 로드 실패 |
| ABS 판정면 위치 | `abs.midPlaneYCm` = 21.59 (플레이트 깊이 중간), `abs.backPlaneYCm` = 0 (뒤 꼭짓점). **가정값** — 원문 확인 목록(10 §14)에 추가 |
| ABS 좌우 판정 | 중간면 기준. 상하는 중간면·끝면 모두 (05 §8.1) |
| 플레이 입력 | 판정기는 "사실"(주자별 이동·아웃 종류·시각, 실책 여부, 안타 루 수)만 넘기고, 기록 분류·타점·자책·득점 인정은 RulesModule이 결정 |
| 같은 시각의 이동 | 앞 주자(높은 루)부터 처리 |
| 결정론 기준값 | `tests/golden_values.hpp` (detmath 해시, 난수 첫 값). 디버그·릴리스 비트 동일 확인 |

### 12.2 단순화 목록 (5단계 이후 정밀화 대상)

| 항목 | 4단계 처리 | 정식 규정 |
|---|---|---|
| 자책점 | 실책 출루 주자·실책 진루 득점·포일 득점·재구성 3아웃 이후 득점을 비자책 처리. 팀 비자책과 투수 개인 비자책 구분 없음 | 9.16 전체 (구원 투수 개인 재구성 포함) |
| 구원 승리 투수 | 선발이 이닝 요건 미달이면 아웃 수가 가장 많은 구원 투수 (동률이면 먼저 등판) | 기록원 판단 "가장 효과적인 투수" |
| 강우 콜드 점수 | 중단 시점 점수 그대로 | 미완료 이닝 처리·서스펜디드 규정 |
| 야수 투수 등판, 더블 스위치 | 미지원 (투수 위치로의 수비 위치 변경은 거부) | 5단계에서 교체 규칙 확장 |
| 실책 판정 | 판정기가 실책 여부를 지정 | 동일 (M2 수비 판정기에서 생성) |
| 도루 | 투구 전에 별도 플레이로 판정 (투구와 동시 진행 아님). 1→2루, 드물게 2→3루. 홈 스틸 없음 | 투구와 함께 진행, 포수 송구 판정 (7단계 물리) |
| 감독 AI 교체 | 투수 교체·고의4구·희생번트만. 대타·대주자·대수비·마운드 방문 AI 없음 (규칙 엔진은 지원) | M3·5단계에서 AI 확장 |
| 견제 | 견제 AI·견제사 없음 (규칙 엔진은 지원) | M3 이후 |
| 타구 비거리 | 진공 포물선 × 공기 저항 비율 × 기온·바람 보정 (간이 탄도) | 7단계 물리 판정기 |
| ABS 투구 위치 | 중간면·끝면 위치를 같은 x, z−3cm로 근사 | 투구 궤적 적분 (7단계) |
| 수비 판정 | 땅볼: 내야수 각도 간격 + 타구 속도 로지스틱. 뜬공: 낙하 지점까지 도달 여유 시간 시그모이드. 송구 아웃은 플레이당 1명까지 | 수비수 이동·송구 시뮬레이션 (7단계) |

### 12.3 M2에서 확정한 구현 결정

| 항목 | 결정 |
|---|---|
| 판정기 교체 구조 | `IPlayModel` 인터페이스 (투구 결정 → 투구 → 스윙 결정 → 접촉 → 타구 → 수비·주루). 4단계 구현은 `StatisticalModel`. 직접 플레이·물리 판정기는 같은 인터페이스로 교체 |
| 보정 데이터 | `calibration.json`의 키 = `ModelParams` 필드명 (M2 100개, M3 114개). 누락·미지 키는 로드 실패. 코드 안 상수 금지 |
| 엔진 이벤트 | 엔진이 만든 투구 궤적·타구·도루 시도는 `RulesModule::Record`로 같은 순번 체계에 기록. 수비 기록(자살·보살·실책)은 `FieldingCredit` 이벤트 |
| 박스스코어 | 이벤트 스트림만으로 집계 (`BoxScoreBuilder`) |
| 정합성 검사 | 득점(최종 점수 = 타자 득점 합 = 상대 투수 실점 합 = 라인스코어 합), 타석 = 타수+볼넷+고의4구+사구+희생플라이+희생번트+타격방해, 안타(타자 = 상대 투수), 타석 = 상대 투수 상대 타자 수, 자살 = 투수 아웃 수, 하프이닝 아웃 3개, 승·패 투수 각 1명, 자책 ≤ 실점 |
| 이벤트 해시 | JSONL 텍스트(실수 소수 3자리 고정)의 FNV-1a 64. 시즌 해시는 경기 해시를 일정 순서로 결합 |
| 간이 시즌 | 원형 라운드로빈 (10팀: 9라운드 × 16회 = 팀당 144경기, 홈 72). 하루 경기는 병렬 실행 후 일정 순서로 병합 — 스레드 수와 무관하게 같은 결과 |
| 투수 휴식 | 50구 이상 등판 후 4일, 전날 30구 이상이면 휴식, 이틀 연속 등판 후 휴식 |
| 경기 시간 | 투구 간격(템포·주자 유무) + 투구 후 처리 시간 + 타자 교대 + 이닝 교대 + 투수 교체 시간 |

### 12.4 M3에서 확정한 구현 결정

| 항목 | 결정 |
|---|---|
| 보정 목표 | `data/calibration/kbo_targets_2026.json` — KBO 공식 팀 기록 리그 합계 (시즌 표시 미확인, "2026 추정"). 투구 수/타석·경기 시간은 가정값 |
| 보정 도구 | `kbu calib` (목표 대비 표, `--csv`), `tools/calibration/tune.py` (지표-계수 짝 비례 조정). 보정 시드와 검증 시드를 분리해 확인 |
| 반응성 | `kbu respond` — 전원 50 리그, 시험 팀 1개 능력치만 변경, 같은 시드 묶음(공통 난수). 테스트는 양 끝 방향만 빠르게 확인 |
| 감독 AI 추가 | 대타(공격력 차), 대주자(주력 차), 수비 불가 선수 자동 대수비, 경기 후반 리드 시 핵심 위치 수비 강화, 위기 시 마운드 방문, 1루 견제·견제사. 교체로 수비 공백이 생기면 교체하지 않음 |
| 선발 투구 수 한도 | 감독 한도 + 체력 보정 (체력 좋은 선발은 더 길게) |
| 사구 | 몸쪽으로 6cm 이상 벗어난 공부터 거리에 비례 |
| 희생번트 | 무사(1사는 드물게) 1·2루, 3점 차 이내. 접전·후반·약한 타자일수록 자주. 도루 등으로 상황이 바뀌면 작전 해제 |
