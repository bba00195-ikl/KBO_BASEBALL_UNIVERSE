# 07. DATA ARCHITECTURE — 데이터 구조

> 문서 버전: v0.2 (2단계 검토 반영)
> 관련 문서: 03~06(도메인 정의), 08(저장 기술)
> 이 문서의 엔티티·필드 이름이 전 문서의 **기준 정의**다. 다른 문서와 충돌 시 이 문서를 기준으로 수정한다.

---

## 1. 데이터 설계 원칙

1. **데이터 비종속**: 엔진은 어떤 구단·선수·리그 데이터도 가정하지 않는다. 모든 콘텐츠는 데이터 팩에서 온다.
2. **원본과 파생의 분리**: 원본(이벤트, 거래, 엔티티 상태)만 저장하고, 기록·순위·통산 등 파생값은 재계산할 수 있어야 한다. (성능을 위해 캐시는 허용하되 재생성 가능해야 함)
3. **불변 데이터 팩, 가변 세이브**: 데이터 팩은 읽기 전용. 게임 진행 중 변경은 세이브(유니버스 DB)에만 기록한다.
4. **이력 보존**: 이름·연고지·소속·능력치·계약 등 시간에 따라 변하는 값은 "현재값 + 이력" 구조로 보관한다.
5. **변경은 거래로만**: 선수 상태·소속 변경은 거래(Transaction) 레코드를 통해서만 일어난다 (감사 추적).
6. **스키마 버전 관리**: 모든 저장 데이터는 스키마 버전을 가지며, 마이그레이션으로 구버전 세이브를 불러온다.

---

## 2. 전체 데이터 구조

### 2.1 계층

```
[데이터 팩 (DataPack, 읽기 전용)]
   ├─ manifest       : 팩 ID, 버전, 스키마 버전, 의존 팩, 라이선스 표기
   ├─ rulesets/      : KBO_BASE, KBO_2025, KBO_2026 … (05)
   ├─ calibration/   : 리그 환경 프로필, 확률 모델 파라미터 (06 §3)
   ├─ definitions/   : 구종, 포지션, 부상 유형, 능력치 정의, 시상 정의
   ├─ world/         : 리그, 구단, 구장, 선수, 스태프 초기 데이터
   └─ generators/    : 이름 풀, 출신 학교, 국적 분포, 신인 능력치 분포

[유니버스 세이브 (Universe Save, 가변)]
   ├─ meta           : 세이브 ID, 스키마 버전, 사용 데이터 팩 목록·버전, 유니버스 시드, 현재 날짜
   ├─ entities       : 선수, 구단, 리그, 구장, 스태프 (현재 상태 + 이력)
   ├─ seasons        : 시즌, 일정, 순위 스냅샷, 포스트시즌 결과
   ├─ games          : 경기, 이벤트 로그, 박스스코어
   ├─ stats          : 시즌·통산 집계 (파생·캐시)
   ├─ transactions   : 모든 거래 기록
   ├─ custom_rules   : 사용자 오버라이드 RuleSet
   └─ settings       : 해당 유니버스의 게임 설정

[사용자 설정 (User Settings, 세이브와 별개)]
   └─ 조작, 화면, 난이도 기본값, 표시 옵션
```

### 2.2 식별자 (ID) 규칙

| 규칙 | 내용 |
|---|---|
| 형식 | 엔티티 접두어 + 고유값. 예: `PLY_01JD…`, `TEAM_…`, `LEAG_…`, `STAD_…`, `GAME_…`, `TXN_…` |
| 고유값 | 시간 정렬 가능한 고유 ID(ULID 계열) — 세이브 내에서 생성 |
| 데이터 팩 ID | 팩 원본 ID는 `팩ID:로컬ID` 형식으로 보존 (예: `kbo2026:player_00123`). 세이브 생성 시 세이브 내부 ID로 매핑하고 원본 ID는 참조용으로 유지 |
| 불변성 | ID는 절대 바뀌지 않는다. 구단명 변경·인수에도 ID 유지 |
| 금지 | 이름·등번호·구단명 등 의미 있는 값을 키로 사용 금지 |

---

## 3. 엔티티 정의

> 타입 표기: `int`, `float`, `string`, `date`, `id<엔티티>`, `enum`, `list<…>`, `map<…>`. `[H]` = 이력 관리 대상.

### 3.1 선수 (Player)

| 필드 | 타입 | 설명 |
|---|---|---|
| `player_id` | id | |
| `source_ref` | string | 데이터 팩 원본 ID (선택) |
| `name_ko`, `name_en` | string [H] | 개명 대비 이력 |
| `birth_date` | date | 나이는 파생 |
| `nationality` | list<string> | 복수 국적 지원 |
| `birth_place`, `schools` | string, list | 드래프트 구분(고졸/대졸) 판정 근거 |
| `throws`, `bats` | enum | L/R/S(양타)/A(양투) |
| `height_cm`, `weight_kg` | int [H] | ABS 존 계산 |
| `status` | enum [H] | 03 §1.1 |
| `team_id` | id<Team> [H] | 보유권 구단 (1군 구단 기준). 상무 복무 중에도 원소속 구단 유지 |
| `assigned_team_id` | id<Team> [H] | 실제로 경기에 나서는 팀 (1군 구단 / 그 퓨처스 팀 / 상무 팀 / 해외 간이 리그 팀) |
| `roster_level` | enum [H] | 1군 엔트리 / 퓨처스 / 육성 / 군 복무 / 부상자 명단 등 (status와 함께 로스터 규정 검증에 사용) |
| `registered_role` | enum [H] | 투수 / 야수 / 투타겸업 (03 §2.8) |
| `entry_path` | enum | 입단 경로: 고졸 / 대졸 / 해외 복귀 / 독립리그 / 외국인 / 육성 — FA 자격 연수 계산 (05 §3.1) |
| `domestic_status` | enum [H] | 국내 선수 / 외국인 / 아시아쿼터 / 국내 선수 인정 예외 — 외국인 한도 계산 (05 §2.5) |
| `uniform_number` | int [H] | |
| `positions` | map<Position, int> | 포지션 숙련도 |
| `primary_position` | enum | |
| `batting_attrs` | map<AttrId, AttrValue> [H] | 03 §2.2. AttrValue = {current, potential_cap} |
| `pitching_attrs` | map<AttrId, AttrValue> [H] | 03 §2.4 (야수도 보유 가능 — 이도류 대비) |
| `pitch_repertoire` | list<{pitch_type, proficiency, velo_ratio, movement}> [H] | |
| `hidden_attrs` | map<AttrId, int> | POT, DUR, WRK, MEN 등 |
| `tendencies` | map | 발사각·당겨치기·템포 등 성향 |
| `condition` | {stamina, fatigue, form, morale} | 일일 갱신, 이력은 저장하지 않음(스냅샷 옵션) |
| `injury` | list<InjuryRecord> | 현재·과거 부상 |
| `military` | MilitaryRecord | 병역 상태, 복무 이력 |
| `service_time` | {seasons, days_by_season} | FA 자격 계산 (05 §3.1) — 거래·등록 기록에서 파생, 캐시 |
| `contract_id` | id<Contract> | 현재 계약 |
| `draft_ref` | id<DraftPick> | 입단 지명 정보 |
| `appearance_ref` | string | 3D 외형 데이터 참조 (7단계) |

### 3.2 구단 (Team)

| 필드 | 타입 | 설명 |
|---|---|---|
| `team_id` | id | |
| `names` | {full, short, en} [H] | |
| `city` | string [H] | 연고지 |
| `founded_year` | int | |
| `parent_company` | string [H] | |
| `home_stadium_id` | id<Stadium> [H] | |
| `brand` | {colors, logo_ref, uniform_sets} [H] | |
| `affiliates` | list<id<Team>> | 퓨처스 팀 등 연계 팀 |
| `staff` | list<{staff_id, role}> [H] | |
| `finance` | FinanceState | 예산, 잔액, 인기도, 시설 등급 |
| `state` | enum | ACTIVE / DEFUNCT |
| `retired_numbers` | list<{number, player_id, season}> | |
| `ai_profile` | map | 단장 성향 (AI 구단) |
| `controlled_by` | enum | USER / AI |

### 3.3 구장 (Stadium)

`stadium_id`, `name`[H], `city`, `capacity`, `fence_profile`(각도별 거리·높이 목록), `foul_territory`, `surface`, `roof`(none/dome/retractable), `altitude_m`, `climate_profile`, `model_ref`(3D).

### 3.4 리그·시즌

| 엔티티 | 주요 필드 |
|---|---|
| League | `league_id`, `name`[H], `level`(1군/퓨처스/사용자), `parent_league_id`, `structure`(Division 트리), `ruleset_ref`, `environment_profile_ref` |
| Division | `division_id`, `league_id`, `name`, `parent_division_id`, `team_ids` [시즌별] |
| Season | `season_id`, `league_id`, `year`, `ruleset_snapshot`(확정된 규정 전체 사본), `phase`(오프시즌/캠프/시범/정규/포스트/종료), `team_ids` |
| ScheduleEntry | `game_id`, `season_id`, `date`, `home_team_id`, `away_team_id`, `stadium_id`, `game_type`(정규/포스트/올스타/시범/타이브레이커), `status`(예정/완료/취소/서스펜디드), `original_date` |
| PostseasonFormat | `rounds: list<{round_id, name, participants(seed 규칙), wins_needed, max_games, advantage, home_pattern, next_round}>` |
| StandingsSnapshot | `season_id`, `date`, `rows: list<{team_id, W, L, T, pct, gb, streak, …}>` (파생·캐시) |

### 3.5 계약 (Contract)

`contract_id`, `player_id`, `team_id`, `type`(03 §7.1), `signed_date`, `start_season`, `end_season`, `signing_bonus`(지급 일정), `salary_by_season`, `options`(조건·금액), `clauses`, `fa_grade_at_signing`, `status`(유효/만료/해지).

통화 단위는 원(KRW) 정수. 외국인 계약은 계약 당시 달러 금액과 환산 기준을 함께 저장.

### 3.6 거래 (Transaction)

모든 상태 변경의 원본 기록. **추가만 가능(append-only)**.

| 필드 | 설명 |
|---|---|
| `txn_id`, `date`, `season_id` | |
| `type` | SIGN, RELEASE, TRADE, FA_SIGN, FA_COMPENSATION, DRAFT_PICK, REGISTER_1ST, DEREGISTER_1ST, IL_PLACE, IL_ACTIVATE, ENLIST, DISCHARGE, RETIRE, CONVERT_DEVELOPMENT, SUSPEND, POSTING, RETURN_FROM_OVERSEAS, EDITOR_CHANGE … |
| `players`, `teams` | 관련 엔티티 |
| `payload` | 유형별 상세 (트레이드 구성, 보상 내용 등) |
| `rule_check` | 실행 시 규정 검증 결과 (05 §12) |
| `actor` | USER / AI / SYSTEM / EDITOR |

선수 경력, 이적 이력, 등록일수, 군 복무 이력은 거래 기록에서 파생된다.

### 3.7 드래프트

`DraftClass(season, prospects)`, `Prospect(player_id, source(고교/대학/해외/독립), scouting_reports)`, `DraftPick(pick_id, season, round, order, original_team, current_owner_team, selected_player_id)`. 지명권 트레이드는 `current_owner_team` 변경 + 거래 기록.

### 3.8 스태프 (Staff)

`staff_id`, 이름, 생년월일, 직책 이력, 능력치(04 §2.3), 성향, 계약, 출신(전직 선수일 경우 `player_id` 연결).

### 3.9 스카우팅 리포트 (v0.2 추가, Q13)

`ScoutingReport(team_id, player_id, date, estimated_attrs, error_band, observations, scout_staff_id)`

- 구단별로 선수에 대한 추정치를 보관한다. 실제 능력치(`batting_attrs` 등)와 분리된 데이터.
- AI 구단의 트레이드·FA·드래프트 판단은 실제 값이 아닌 자기 구단 스카우팅 리포트를 사용한다.
- 용량 관리: 구단별 최신 리포트만 유지, 이력은 드래프트 대상자에 한해 보관.

### 3.10 구조 제약 (v0.2 추가 — 확장성 검토 결과)

| 제약 | 내용 |
|---|---|
| 팀–리그 소속 | 한 팀은 한 시즌에 **정확히 하나의 리그**에 소속된다. 1군 구단과 퓨처스 팀은 별도 Team 엔티티이며 `affiliates`로 연결된다 |
| 리그 간 경기 | 인터리그는 리그 소속을 바꾸지 않고, 일정 규칙(ScheduleFormat)의 리그 간 경기 정의로 표현한다 |
| 상무 등 군 팀 | 퓨처스리그에 소속된 독립 Team. 소속 선수의 `team_id`는 원소속 구단, `assigned_team_id`만 군 팀 |
| 시즌 중 구조 변경 | 리그·디비전 구성 변경은 오프시즌에만 (04 §2.2) |
| 미래 시즌 규정 | 실제 규정 데이터가 없는 미래 시즌은 직전 시즌 RuleSet을 자동 상속하고, 금액 항목은 물가 지수 규칙으로 조정 가능 (05 §1.5) |

---

## 4. 경기 기록

### 4.1 경기 이벤트 로그 (원본)

| 필드 | 설명 |
|---|---|
| `game_id`, `seq` | 경기 내 순번 (정렬 기준) |
| `event_type` | 06 §6.1 목록 |
| `state_key` | 이닝, 초/말, 아웃, 주자 상태, 카운트, 점수 |
| `actors` | 투수, 타자, 수비수, 주자 ID |
| `data` | 이벤트별 상세 (예: PitchThrown = 구종·목표 위치·실제 위치·구속·무브먼트, BattedBall = 타구 속도·발사각·방향·낙구 지점) |
| `rng_trace` (디버그 옵션) | 판정에 사용된 난수 값 |

- 이벤트 로그 + 경기 시드 + 사용 RuleSet 스냅샷 + 경기 전 상태 = **경기 완전 재현 가능**
- 3D 재생(7단계)은 이 이벤트 로그를 입력으로 사용

### 4.2 박스스코어 (파생)

라인스코어, 타자별·투수별 경기 기록, 수비 기록, 결승타, 승·패·세이브·홀드 투수, 관중 수, 경기 시간.

### 4.3 시즌·통산 기록 (파생·캐시)

- `PlayerSeasonStats(player_id, season_id, team_id, league_level, split_key, stats…)` — 시즌 중 이적 시 구단별 행 분리 + 합계 행
- `PlayerCareerStats` — 시즌 기록 합산 (1군/퓨처스 분리)
- `TeamSeasonStats`, `LeagueSeasonStats` (보정 검증용)
- 재계산 도구: 이벤트 로그 → 박스스코어 → 시즌 → 통산을 언제든 다시 만들 수 있음

---

## 5. 사용자 지정 데이터와 KBO 데이터의 충돌 방지

| 상황 | 처리 |
|---|---|
| KBO 리그를 복제해 사용자 리그 생성 | 모든 엔티티에 새 ID 발급, `source_ref`로 원본 추적 |
| KBO 선수를 에디터로 수정 | 세이브 내부 값만 변경. 데이터 팩 원본은 불변. 수정 이력 기록 (§7) |
| KBO RuleSet 일부 변경 | 원본 수정 불가. 사용자 오버라이드 계층(05 §1.1)에만 기록 |
| 데이터 팩 업데이트 | 기존 세이브는 생성 시 팩 버전에 고정. 새 팩은 새 유니버스에서 사용 (기존 세이브에 반영하는 "로스터 업데이트" 기능은 별도 병합 규칙 필요 — Q30) |
| 사용자 데이터 팩 | 사용자 제작 팩은 별도 네임스페이스(`user:…`)로 구분 |

---

## 6. 저장 및 불러오기

### 6.1 저장 방식 (제안 — 08 문서에서 확정)

| 대상 | 형식 |
|---|---|
| 데이터 팩 | 사람이 읽고 버전 관리 가능한 텍스트(JSON/YAML) 원본 → 배포 시 이진/DB로 빌드 |
| 유니버스 세이브 | 단일 파일 임베디드 관계형 DB (SQLite) — 트랜잭션, 무결성 제약, 부분 조회, 대용량 기록에 적합 |
| 사용자 설정 | JSON |

### 6.2 장기 세이브 용량 관리

| 데이터 | 정책 |
|---|---|
| 1군 경기 이벤트 | 전체 보관 (기본) |
| 퓨처스 경기 이벤트 | 기본 요약 보관 (박스스코어 + 주요 이벤트), 옵션으로 전체 보관 |
| 오래된 시즌 이벤트 | N시즌 경과 후 압축 보관 또는 박스스코어만 유지 (옵션). **시즌·통산 기록은 영구 보관** |
| 일일 상태 스냅샷 | 저장하지 않음 (필요 시 거래·이벤트에서 재구성) |

용량 추정 (제안, 4단계에서 측정): 1군 1경기 이벤트 약 300~400투구 → 압축 전 수십 KB 수준. 50시즌 × 720경기 = 36,000경기 → 수 GB 이하 목표.

### 6.3 저장 시점·안전성

- 자동 저장: 날짜 진행 단위, 경기 종료, 거래 직후
- 원자적 저장: DB 트랜잭션. 저장 중 종료돼도 이전 상태 유지
- 세이브 슬롯 + 백업(최근 N개 자동 백업)
- 불러오기 시: 스키마 버전 확인 → 필요 시 마이그레이션 → 무결성 검사(§7)

---

## 7. 데이터 무결성

### 7.1 무결성 규칙 (예)

| 범주 | 규칙 |
|---|---|
| 참조 | 모든 `id<…>` 참조 대상 존재 (DB 외래키) |
| 유일성 | 같은 구단 같은 시점 등번호 중복 금지, ID 유일 |
| 규정 | 1군 엔트리 수, 외국인 수, 소속 정원 (05 §12 검증기와 동일 규칙 재사용) |
| 기록 | 경기 기록 정합성 (06 §6.3), 시즌 합계 = 경기 합계 |
| 시간 | 계약 기간 연속성, 이력 구간 겹침 금지, 미래 날짜 이벤트 금지 |
| 상태 | 은퇴 선수의 1군 등록 금지, 복무 중 1군 출전 금지 |

### 7.2 검사 시점

- 거래 실행 전 (사전 검증) / 후 (사후 검증)
- 세이브 불러오기 시 전체 검사 (빠른 검사 + 정밀 검사 옵션)
- 자동화 테스트: 50시즌 연속 시뮬레이션 후 전체 검사 (G4)

### 7.3 에디터 변경 기록

에디터를 통한 모든 변경은 `EDITOR_CHANGE` 거래로 기록 (변경 전·후 값). 기록 화면에서 "편집된 데이터" 표시 가능.

---

## 8. 질문 및 결정

> v0.2: 아래 질문은 모두 제안안으로 확정되었다. 결정 내용은 [00_DECISION_LOG.md](00_DECISION_LOG.md) 참고.

| ID | 질문 | 제안 |
|---|---|---|
| Q30 | 진행 중 세이브에 새 데이터 팩(실제 로스터 업데이트)을 반영하는 기능이 필요한가? | 필요 시 병합 규칙(선수 매칭·충돌 처리) 별도 설계. 초기 범위 제외 제안 |
| Q31 | 사용자 데이터 팩 공유(모드 지원) 범위? | 팩 형식을 공개 가능한 텍스트 형식으로 설계, 공유 기능은 후순위 |
| Q32 | 오래된 시즌 이벤트 로그 보관 정책 기본값(전체 영구 보관 vs 일정 기간 후 요약)? | 기본 전체 보관, 용량 경고 시 사용자 선택 |
