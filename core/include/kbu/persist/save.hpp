#pragma once

#include "kbu/base/result.hpp"
#include "kbu/universe/universe.hpp"

#include <filesystem>
#include <memory>
#include <string>
#include <vector>

struct sqlite3;

// 유니버스 저장·불러오기 (15 §5.2, §5.3).
// - 저장은 한 트랜잭션(원자성). 경기는 추가만(증분), 시즌 상태·메타는 교체.
// - 저장 직전 파일을 최근 N개 백업(file.bak1 이 가장 최근).
// - 불러오기: 스키마 버전 확인 → 순차 마이그레이션 → 상태 복원 → 이벤트로 기록 재계산.
namespace kbu::persist {

// 1 = 5단계 M1 (1군만), 2 = M2 (선수 상태·스태프·거래·부상, 리그별 시즌 단계)
constexpr int kSchemaVersion = 3;

// SQLite 연결 (RAII)
class Database
{
public:
    static Result<std::unique_ptr<Database>> Open(const std::filesystem::path& file, bool create);
    ~Database();
    Database(const Database&) = delete;
    Database& operator=(const Database&) = delete;

    Status Exec(const std::string& sql);
    Result<int> SchemaVersion();
    sqlite3* Handle() { return db; }

private:
    Database() = default;
    sqlite3* db = nullptr;
};

struct Migration
{
    int fromVersion = 0; // 이 버전을 fromVersion + 1 로 올린다
    std::string description;
    Status (*apply)(Database& db) = nullptr;
};

// 등록된 마이그레이션 (버전 순). 1 → 2: 선수 상태·스태프·부상 테이블, 거래 열 확장.
const std::vector<Migration>& Migrations();

// from → to 까지 순차 적용 (한 트랜잭션). 테스트에서 임의 목록으로도 호출한다.
Status RunMigrations(Database& db, int targetVersion, const std::vector<Migration>& migrations);

struct SaveOptions
{
    int backups = 3;
};

// 저장 후 이미 저장된 지난 시즌 경기는 메모리에서 내린다 (그래서 Universe& 를 받는다).
Status SaveUniverse(universe::Universe& u, const std::filesystem::path& file, const SaveOptions& opt = {});

// 저장 목록에 보여 줄 내용만 빨리 읽는다
struct SaveInfo
{
    std::string date;
    std::string team; // 사용자 구단 (예전 저장이면 빈 값)
};
Result<SaveInfo> PeekSave(const std::filesystem::path& file);

struct LoadOptions
{
    std::filesystem::path packDir; // 비우면 저장된 경로
    bool allowPackChange = false;  // 데이터 팩 내용 해시가 달라도 진행
};

Result<std::unique_ptr<universe::Universe>> LoadUniverse(const std::filesystem::path& file,
                                                         const LoadOptions& opt = {});

// 저장소에서 경기 한 개 (지난 시즌 포함)
Result<universe::GameRecord> LoadGame(const std::filesystem::path& file, GameId id);

// 저장소에서 어느 날부터의 거래 (지난해 것도 있다)
Result<std::vector<universe::Transaction>> LoadDeals(const std::filesystem::path& file, calendar::Date from);

// 저장소 무결성: SQLite integrity_check + foreign_key_check + 경기 이벤트 해시(full)
std::vector<std::string> CheckDatabase(const std::filesystem::path& file, bool full);

// 데이터 팩 내용 해시 (JSON 파일 이름·바이트, 이름 순)
std::uint64_t PackContentHash(const std::filesystem::path& packDir);
// 구장 자료(stadiums.json 과 구단의 홈구장)를 뺀 해시. 이것이 같으면 구장이 바뀐 뒤에도 예전 저장을 연다
std::uint64_t PackWorldHash(const std::filesystem::path& packDir);

} // namespace kbu::persist
