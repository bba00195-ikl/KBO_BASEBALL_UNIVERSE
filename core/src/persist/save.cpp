#include "kbu/persist/save.hpp"

#include "kbu/base/assert.hpp"
#include "kbu/match/event_io.hpp"
#include "kbu/persist/bytes.hpp"
#include "kbu/persist/event_codec.hpp"
#include "kbu/random/rng.hpp"

#include "kbu_sqlite_rename.h" // sqlite3.h 보다 먼저
#include <sqlite3.h>

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <set>
#include <sstream>

namespace kbu::persist {

using calendar::Date;
using namespace kbu::universe;

// ---------- 직렬화 (구조체별 필드) ----------

namespace {

// 상태 BLOB 형식 버전 (meta.blob_version). 1 = M1 (IoCore 에 투수 등판 기록, LeagueSeason 에 단계 없음).
// 불러오기 중에만 바뀐다 (단일 스레드).
// 2 = M2 (선수 상태·스태프·서스펜디드), 3 = 일정 경기에 서스펜디드 재개 표시, 4 = 오버롤 변환표,
// 5 = M3 (계약·FA·재정·지명권 양도).
constexpr int kBlobVersion = 9; // 9 = 외국인 시장 (사용자 제시, 아시아쿼터 교체 횟수), 8 = 선수 연도별 오버롤, 7 = 6단계 M3: 사용자 라인업·로테이션 (UserControl, 서스펜디드 경기 구성)
int g_blobVersion = kBlobVersion;

template <class A> void IoDate(A& a, Date& d)
{
    int v = d.Days();
    a(v);
    if constexpr (A::kReading) {
        d = Date(v);
    }
}

template <class A, class T, std::size_t N> void IoArr(A& a, std::array<T, N>& arr)
{
    for (auto& v : arr) {
        a(v);
    }
}

template <class A> void Io(A& a, match::PitcherUsage& u)
{
    a(u.pitcher), a(u.team), a(u.pitches), a(u.starter);
}

template <class A> void Io(A& a, league::ScheduledGame& g)
{
    a(g.id), a(g.league);
    IoDate(a, g.date);
    IoDate(a, g.originalDate);
    a(g.away), a(g.home), a(g.type), a(g.status), a(g.doubleheader);
    a.Str(g.roundId);
    a(g.seriesGame);
    if (g_blobVersion >= 3) {
        a(g.resumed);
    }
}

template <class A> void Io(A& a, league::SeriesState& s)
{
    a(s.higher), a(s.lower), a(s.higherSeed), a(s.lowerSeed), a(s.winsHigher), a(s.winsLower), a(s.gamesPlayed);
    a(s.ties), a(s.ready), a(s.done), a(s.winner);
}

template <class A> void Io(A& a, league::TiebreakResult& t)
{
    a(t.winner), a(t.loser);
}

template <class A> void Io(A& a, league::StandingRow& r)
{
    a(r.team), a(r.wins), a(r.losses), a(r.ties), a(r.runsFor), a(r.runsAgainst);
    a(r.homeW), a(r.homeL), a(r.homeT), a(r.awayW), a(r.awayL), a(r.awayT), a(r.last10W), a(r.last10L), a(r.last10T);
    a.Str(r.streak);
    a.Bits(r.pct);
    a.Bits(r.gamesBehind);
    a(r.displayRank), a(r.magicNumber), a(r.tragicNumber);
}

template <class A> void Io(A& a, match::TeamSetup& t)
{
    a(t.team), a(t.rotationSlot);
    IoVector(a, t.unavailable, [](A& ar, PlayerId& p) { ar(p); });
    IoVector(a, t.roster, [](A& ar, PlayerId& p) { ar(p); });
    IoVector(a, t.lineupBonus, [](A& ar, std::pair<PlayerId, double>& b) {
        ar(b.first);
        ar.Bits(b.second);
    });
    if (g_blobVersion >= 7) {
        a(t.userLineup);
        for (auto& p : t.userOrder) {
            a(p);
        }
        for (auto& p : t.userPositions) {
            a(p);
        }
        a(t.userStarter);
    }
}

template <class A> void Io(A& a, match::GameSetup& g)
{
    Io(a, g.away);
    Io(a, g.home);
    a(g.seed), a(g.month);
    a(g.injuries.enabled);
    a.Bits(g.injuries.hitByPitch);
    a.Bits(g.injuries.runningPerPlay);
    a.Bits(g.injuries.fieldingPerBip);
    a.Bits(g.injuries.pitchingPerPitch);
    a.Bits(g.injuries.pitchingFatigueMult);
    IoVector(a, g.injuries.multiplier, [](A& ar, std::pair<PlayerId, double>& m) {
        ar(m.first);
        ar.Bits(m.second);
    });
    a.Bits(g.rainStopPerPa);
    a(g.suspendedOnly), a(g.resumeAfterPa);
}

template <class A> void Io(A& a, SuspendedGame& g)
{
    std::uint64_t index = g.index;
    a(index);
    g.index = static_cast<std::size_t>(index);
    IoDate(a, g.suspendedOn);
    IoDate(a, g.resumeDate);
    a.Str(g.rulesetId);
    Io(a, g.setup);
    a(g.atPa);
}

template <class A> void Io(A& a, LeagueSeason& s)
{
    a(s.league), a(s.year);
    a.Str(s.rulesetId);
    a.Str(s.postseasonRulesetId);
    IoVector(a, s.schedule, [](A& ar, league::ScheduledGame& g) { Io(ar, g); });
    IoDate(a, s.regularEnd);
    IoVector(a, s.tiebreaks, [](A& ar, league::TiebreakResult& t) { Io(ar, t); });
    IoVector(a, s.seeds, [](A& ar, TeamId& t) { ar(t); });
    IoVector(a, s.series, [](A& ar, league::SeriesState& x) { Io(ar, x); });
    a(s.champion), a(s.rainouts), a(s.doubleheaders);
    if (g_blobVersion >= 2) {
        a(s.phase);
        a(s.seasonHash);
        a(s.calledGames), a(s.noGames);
        IoVector(a, s.suspended, [](A& ar, SuspendedGame& g) { Io(ar, g); });
    }
    if (g_blobVersion >= 6) {
        IoVector(a, s.teams, [](A& ar, TeamId& t) { ar(t); });
        IoVector(a, s.divisions, [](A& ar, std::vector<TeamId>& d) { IoVector(ar, d, [](A& r2, TeamId& t) { r2(t); }); });
    }
}

template <class A> void Io(A& a, stats::BattingStats& b)
{
    a(b.g), a(b.gs), a(b.pa), a(b.ab), a(b.r), a(b.h), a(b.d2), a(b.d3), a(b.hr), a(b.rbi), a(b.bb), a(b.ibb);
    a(b.hbp), a(b.so), a(b.sf), a(b.sh), a(b.ci), a(b.gidp), a(b.roe), a(b.fc), a(b.sb), a(b.cs), a(b.gwrbi);
}

template <class A> void Io(A& a, stats::PitchingStats& p)
{
    a(p.g), a(p.gs), a(p.w), a(p.l), a(p.sv), a(p.hld), a(p.bs), a(p.cg), a(p.sho), a(p.outs), a(p.bf);
    a(p.pitches), a(p.strikes), a(p.h), a(p.r), a(p.er), a(p.bb), a(p.ibb), a(p.hbp), a(p.so), a(p.hr), a(p.wp);
    a(p.bk);
}

template <class A> void Io(A& a, stats::FieldingStats& f)
{
    IoArr(a, f.games);
    IoArr(a, f.outs);
    a(f.po), a(f.a), a(f.e);
    IoArr(a, f.chances);
    for (double& v : f.oaa) {
        a.Bits(v);
    }
}

template <class A> void Io(A& a, stats::SplitLine& s)
{
    a(s.pa), a(s.ab), a(s.h), a(s.d2), a(s.d3), a(s.hr), a(s.bb), a(s.hbp), a(s.so), a(s.sf), a(s.rbi);
}

template <class A> void Io(A& a, stats::PlayerLine& l)
{
    a(l.player), a(l.team);
    Io(a, l.bat);
    Io(a, l.pit);
    Io(a, l.fld);
    for (auto& s : l.batSplits) {
        Io(a, s);
    }
    for (auto& s : l.pitSplits) {
        Io(a, s);
    }
    IoArr(a, l.paByResult);
    IoArr(a, l.advOpp);
    IoArr(a, l.advBases);
    IoArr(a, l.advOuts);
}

template <class A> void Io(A& a, stats::LeagueAccum& L)
{
    for (double& v : L.reRuns) {
        a.Bits(v);
    }
    IoArr(a, L.reCount);
    for (auto& row : L.preState) {
        IoArr(a, row);
    }
    for (auto& row : L.postState) {
        IoArr(a, row);
    }
    IoArr(a, L.runsOnPlay);
    IoArr(a, L.count);
    IoArr(a, L.advOpp);
    IoArr(a, L.advBases);
    IoArr(a, L.advOuts);
    a(L.games), a(L.runs), a(L.outs);
}

template <class A> void Io(A& a, stats::SeasonStatBook& book)
{
    auto& lines = book.MutableLines();
    std::vector<stats::PlayerLine> v;
    if constexpr (!A::kReading) {
        for (auto& [k, l] : lines) {
            v.push_back(l);
        }
    }
    IoVector(a, v, [](A& ar, stats::PlayerLine& l) { Io(ar, l); });
    if constexpr (A::kReading) {
        lines.clear();
        for (auto& l : v) {
            lines[{l.player.value, l.team.value}] = l;
        }
    }
    Io(a, book.MutableLeague());
    auto& teams = book.MutableTeams();
    std::vector<stats::TeamAccum> t;
    if constexpr (!A::kReading) {
        for (auto& [k, x] : teams) {
            t.push_back(x);
        }
    }
    IoVector(a, t, [](A& ar, stats::TeamAccum& x) {
        ar(x.team), ar(x.home.g), ar(x.home.runsFor), ar(x.home.runsAgainst);
        ar(x.away.g), ar(x.away.runsFor), ar(x.away.runsAgainst);
    });
    if constexpr (A::kReading) {
        teams.clear();
        for (auto& x : t) {
            teams[x.team.value] = x;
        }
    }
}

template <class A> void Io(A& a, SeasonArchive& s)
{
    a(s.year), a(s.league);
    IoVector(a, s.standings, [](A& ar, league::StandingRow& r) { Io(ar, r); });
    IoVector(a, s.series, [](A& ar, league::SeriesState& x) { Io(ar, x); });
    a(s.champion);
    Io(a, s.regular);
    Io(a, s.postseason);
    a(s.hash);
}

// ---- 경제 (M3) ----
template <class A> void Io(A& a, Contract& c)
{
    a(c.type), a(c.startYear), a(c.endYear);
    IoVector(a, c.salary, [](A& ar, Money& m) { ar(m); });
    a(c.bonusTotal), a(c.optionMax);
    a.Bits(c.optionWar);
    a(c.signedYear), a(c.team), a(c.usdSalary);
}

template <class A> void Io(A& a, PlayerEconomy& e)
{
    Io(a, e.contract);
    IoArr(a, e.salaryHistory);
    a(e.faCount), a(e.serviceAtLastFa), a(e.faFiled), a(e.faFrom), a(e.faGrade), a(e.faDays), a(e.holdoutDays);
    a(e.demand), a(e.offer), a(e.arbitration), a(e.overseasYear), a(e.overseasReturn), a(e.overseasLeague);
    a(e.overseasRights), a(e.foreignYears);
}

template <class A> void Io(A& a, SeasonLedger& l)
{
    a(l.year), a(l.opening);
    IoArr(a, l.sum);
    a(l.attendance), a(l.homeGames), a(l.capPayroll), a(l.capUpper), a(l.capLower);
}

template <class A> void Io(A& a, TeamFinance& f)
{
    a(f.balance), a(f.budget);
    a.Bits(f.popularity);
    a(f.parentSupport), a(f.style), a(f.capOverStreak), a(f.draftPenalty), a(f.faSignedThisWinter), a(f.foreignChanges);
    if (g_blobVersion >= 9) {
        a(f.asiaChanges);
    }
    Io(a, f.current);
    IoVector(a, f.history, [](A& ar, SeasonLedger& l) { Io(ar, l); });
}

// 유니버스 핵심 상태 (시즌·경기·보관 기록 제외)
template <class A> void IoCore(A& a, UniverseState& s)
{
    a(s.seed);
    IoDate(a, s.date);
    a(s.phase), a(s.year), a(s.nextGameId), a(s.hash), a(s.seasonHash);
    if (g_blobVersion < 2) {
        // M1 투수 등판 기록 (M2 에서는 선수 상태의 피로로 대체) — 읽고 버린다
        std::vector<std::pair<std::uint32_t, std::vector<std::pair<int, int>>>> log;
        IoVector(a, log, [](A& ar, std::pair<std::uint32_t, std::vector<std::pair<int, int>>>& e) {
            ar(e.first);
            IoVector(ar, e.second, [](A& r2, std::pair<int, int>& o) { r2(o.first), r2(o.second); });
        });
    } else {
        a(s.nextTxnId), a(s.savedTxnId), a(s.nextStaffId), a(s.generatedPlayers);
        std::vector<std::pair<std::uint32_t, std::vector<int>>> rn;
        if constexpr (!A::kReading) {
            for (auto& [k, v] : s.retiredNumbers) {
                rn.emplace_back(k, v);
            }
        }
        IoVector(a, rn, [](A& ar, std::pair<std::uint32_t, std::vector<int>>& e) {
            ar(e.first);
            IoVector(ar, e.second, [](A& r2, int& x) { r2(x); });
        });
        if constexpr (A::kReading) {
            s.retiredNumbers.clear();
            for (auto& [k, v] : rn) {
                s.retiredNumbers[k] = v;
            }
        }
    }
    std::vector<std::pair<std::uint32_t, int>> tg;
    if constexpr (!A::kReading) {
        for (auto& [k, v] : s.teamGamesThisSeason) {
            tg.emplace_back(k, v);
        }
    }
    IoVector(a, tg, [](A& ar, std::pair<std::uint32_t, int>& e) { ar(e.first), ar(e.second); });
    std::vector<std::pair<int, std::vector<TeamId>>> prev;
    if constexpr (!A::kReading) {
        for (auto& [k, v] : s.prevSeasonOrder) {
            prev.emplace_back(k, v);
        }
    }
    IoVector(a, prev, [](A& ar, std::pair<int, std::vector<TeamId>>& e) {
        ar(e.first);
        IoVector(ar, e.second, [](A& r2, TeamId& t) { r2(t); });
    });
    if constexpr (A::kReading) {
        s.teamGamesThisSeason.clear();
        for (auto& [k, v] : tg) {
            s.teamGamesThisSeason[k] = v;
        }
        s.prevSeasonOrder.clear();
        for (auto& [k, v] : prev) {
            s.prevSeasonOrder[k] = v;
        }
    }
    if (g_blobVersion >= 4) {
        IoVector(a, s.ovrKnots, [](A& ar, std::pair<double, double>& k) { ar.Bits(k.first), ar.Bits(k.second); }); // 비트 그대로
    }
    if (g_blobVersion >= 5) {
        IoVector(a, s.finance, [](A& ar, TeamFinance& f) { Io(ar, f); });
        IoVector(a, s.pickTrades, [](A& ar, PickTrade& p) { ar(p.year), ar(p.round), ar(p.original), ar(p.owner); });
        a(s.nextTradeId);
    }
    if (g_blobVersion >= 6) {
        IoVector(a, s.awards, [](A& ar, AwardRecord& w) {
            ar(w.year), ar(w.league), ar(w.type);
            ar.Str(w.key);
            ar(w.player), ar(w.team);
            ar.Bits(w.value);
            ar(w.votes);
        });
        IoVector(a, s.tournaments, [](A& ar, TournamentResult& t) {
            ar(t.year);
            ar.Str(t.id);
            ar(t.wins), ar(t.losses), ar(t.medal);
            IoVector(ar, t.roster, [](A& r2, PlayerId& p) { r2(p); });
        });
        IoVector(a, s.allStars, [](A& ar, AllStarResult& x) {
            ar(x.year), ar(x.runs[0]), ar(x.runs[1]);
            IoVector(ar, x.rosters[0], [](A& r2, PlayerId& p) { r2(p); });
            IoVector(ar, x.rosters[1], [](A& r2, PlayerId& p) { r2(p); });
        });
        auto ioTeams = [](A& ar, std::vector<TeamId>& v) { IoVector(ar, v, [](A& r2, TeamId& t) { r2(t); }); };
        IoVector(a, s.membership, [&](A& ar, LeagueMembership& m) {
            ioTeams(ar, m.teams);
            IoVector(ar, m.divisions, [&](A& r2, std::vector<TeamId>& d) { ioTeams(r2, d); });
        });
        IoVector(a, s.edits, [](A& ar, EditRecord& e) {
            IoDate(ar, e.date);
            ar.Str(e.target);
            ar(e.id);
            ar.Str(e.field);
            ar.Str(e.before);
            ar.Str(e.after);
        });
        IoVector(a, s.ruleOverrides, [](A& ar, rules::RuleOverride& o) {
            ar.Str(o.key);
            ar.Bits(o.value);
        });
        IoVector(a, s.users, [&](A& ar, UserControl& c) {
            ar(c.team), ar(c.aiRoster), ar(c.aiContract), ar(c.aiDraft), ar(c.aiGame);
            IoVector(ar, c.draftList, [](A& r2, PlayerId& p) { r2(p); });
            IoVector(ar, c.offers, [](A& r2, std::pair<PlayerId, Money>& o) { r2(o.first), r2(o.second); });
            IoVector(ar, c.faOffers, [](A& r2, UserFaOffer& o) { r2(o.player), r2(o.years), r2(o.annual); });
            if (g_blobVersion >= 7) {
                IoVector(ar, c.rotation, [](A& r2, PlayerId& p) { r2(p); });
                ar(c.lineupSet);
                for (auto& p : c.lineupOrder) {
                    ar(p);
                }
                for (auto& p : c.lineupPositions) {
                    ar(p);
                }
            }
            if (g_blobVersion >= 9) {
                IoVector(ar, c.foreignOffers, [](A& r2, UserForeignOffer& o) {
                    r2(o.player), r2(o.usd);
                    IoDate(r2, o.date);
                });
            }
        });
        IoVector(a, s.decisions, [&](A& ar, PendingDecision& d) {
            ar(d.id);
            IoDate(ar, d.created);
            IoDate(ar, d.deadline);
            ar(d.team), ar(d.player);
            ar.Str(d.kind);
            ar.Str(d.text);
            ar(d.value);
            IoVector(ar, d.give, [](A& r2, PlayerId& p) { r2(p); });
            IoVector(ar, d.get, [](A& r2, PlayerId& p) { r2(p); });
            ar(d.other), ar(d.answer);
        });
        a(s.nextDecisionId);
    }
}

// ---- 선수 (능력치 전체: 성장·노화·생성 선수 때문에 팩과 달라진다) ----
template <class A> void Io(A& a, domain::Player& p)
{
    a(p.id);
    a.Str(p.sourceId);
    a.Str(p.nameKo);
    a(p.birthYear), a(p.birthMonth), a(p.birthDay), a(p.throws), a(p.bats), a(p.heightCm), a(p.weightKg);
    a(p.role), a(p.primaryPosition);
    IoArr(a, p.positionSkill);
    IoArr(a, p.bat);
    IoArr(a, p.pit);
    IoArr(a, p.hidden);
    a.Bits(p.fastballKmh);
    a(p.origin), a(p.entryPath), a(p.entryYear);
    IoVector(a, p.arsenal, [](A& ar, domain::PitchSkill& s) { ar(s.typeIndex), ar(s.proficiency); });
    a.Bits(p.tendencies.tempo);
    if (g_blobVersion >= 9) { // 외국인 시장 후보 정보 (docs/30)
        a.Str(p.market.league), a.Str(p.market.team), a.Str(p.market.country), a.Str(p.market.line);
    }
}

template <class A> void Io(A& a, SeasonSummary& s)
{
    a(s.year), a(s.team), a(s.level), a(s.g), a(s.pa), a(s.h), a(s.hr), a(s.rbi), a(s.sb), a(s.outs), a(s.w);
    a(s.sv), a(s.hld), a(s.er), a(s.so);
    a.Bits(s.war);
}

template <class A> void Io(A& a, Person& p)
{
    a(p.status), a(p.org), a(p.developmental), a(p.registered);
    IoDate(a, p.registeredSince);
    IoDate(a, p.lastDeregistered);
    a(p.il.active);
    IoDate(a, p.il.start);
    a(p.il.days);
    IoDate(a, p.il.earliestReturn);
    a(p.il.extensions);
    a(p.ilCreditThisSeason);
    a(p.injury.def);
    IoDate(a, p.injury.start);
    IoDate(a, p.injury.until);
    a(p.injury.inGame);
    a(p.injuryCount);
    IoDate(a, p.lastInjuryEnd);
    a(p.lastInjuryDef);
    a(p.military);
    IoDate(a, p.enlist);
    IoDate(a, p.discharge);
    a(p.sangmuApplied), a(p.sangmuAccepted), a(p.serviceDays), a(p.serviceThisSeason), a(p.uniform);
    IoArr(a, p.baseBat);
    IoArr(a, p.basePit);
    IoArr(a, p.potBat);
    IoArr(a, p.potPit);
    a.Bits(p.baseVelo);
    a.Bits(p.potVelo);
    a(p.condition), a(p.morale), a(p.fatigue);
    IoDate(a, p.lastPitched);
    a(p.pitchDayStreak), a(p.streakStarts);
    IoDate(a, p.lastStart);
    a(p.rust);
    IoDate(a, p.specialEntry);
    a(p.draftYear), a(p.draftRound), a(p.draftPick), a(p.draftTeam), a(p.retiredYear), a(p.hallOfFame);
    a(p.duty.requiredDays), a(p.duty.deadlineYear), a(p.duty.registeredDays), a(p.duty.team), a(p.duty.settled);
    a(p.unsignedYears);
    IoVector(a, p.history, [](A& ar, SeasonSummary& s) { Io(ar, s); });
    if (g_blobVersion >= 5) {
        Io(a, p.econ);
    }
    if (g_blobVersion >= 8) {
        IoVector(a, p.ovrHistory, [](A& ar, SeasonOvr& o) { ar(o.year), ar(o.ovr); });
    }
}

struct PlayerRow
{
    domain::Player player;
    Person person;
};

template <class A> void Io(A& a, PlayerRow& r)
{
    Io(a, r.player);
    Io(a, r.person);
}

template <class A> void Io(A& a, Staff& s)
{
    a(s.id);
    a.Str(s.name);
    a(s.birthYear), a(s.role), a(s.team), a(s.teaching), a(s.tactics), a(s.medical), a(s.evaluation);
    a.Bits(s.aggression);
    a.Bits(s.buntTendency);
    a.Bits(s.quickHook);
    a(s.contractUntil), a(s.formerPlayer), a(s.hiredYear), a(s.retired);
}

template <class T> std::string ToBlob(T& value)
{
    ByteWriter w;
    Io(w, value);
    return Compress(w.buf);
}

template <class T> Status FromBlob(const std::string& blob, T& value, const char* what)
{
    auto raw = Decompress(blob);
    if (!raw) {
        return MakeError(ErrorCode::ParseError, std::string(what) + ": " + raw.GetError().message);
    }
    ByteReader r(raw.Value());
    Io(r, value);
    if (!r.Ok() || !r.AtEnd()) {
        return MakeError(ErrorCode::ParseError, std::string(what) + ": 데이터 손상");
    }
    return Status::Success();
}

// ---------- SQLite 도우미 ----------

class Stmt
{
public:
    Stmt(sqlite3* db, const char* sql)
    {
        rc = sqlite3_prepare_v2(db, sql, -1, &st, nullptr);
        if (rc != SQLITE_OK) {
            error = sqlite3_errmsg(db);
        }
    }
    ~Stmt() { sqlite3_finalize(st); }
    bool Ok() const { return rc == SQLITE_OK; }
    void Int(int i, std::int64_t v) { sqlite3_bind_int64(st, i, v); }
    void Real(int i, double v) { sqlite3_bind_double(st, i, v); }
    void Text(int i, const std::string& s) { sqlite3_bind_text(st, i, s.data(), static_cast<int>(s.size()), SQLITE_TRANSIENT); }
    void Blob(int i, const std::string& s)
    {
        sqlite3_bind_blob(st, i, s.data(), static_cast<int>(s.size()), SQLITE_TRANSIENT);
    }
    void Null(int i) { sqlite3_bind_null(st, i); }
    int Step() { return last = sqlite3_step(st); }
    bool Done() const { return rc == SQLITE_OK && last == SQLITE_DONE; } // 끝까지 읽었는지 (중간 오류와 구분)
    void Reset()
    {
        sqlite3_reset(st);
        sqlite3_clear_bindings(st);
    }
    std::int64_t ColInt(int c) { return sqlite3_column_int64(st, c); }
    double ColReal(int c) { return sqlite3_column_double(st, c); }
    std::string ColText(int c)
    {
        const auto* p = reinterpret_cast<const char*>(sqlite3_column_text(st, c));
        return p ? std::string(p, static_cast<std::size_t>(sqlite3_column_bytes(st, c))) : std::string();
    }
    std::string ColBlob(int c)
    {
        const auto* p = static_cast<const char*>(sqlite3_column_blob(st, c));
        return p ? std::string(p, static_cast<std::size_t>(sqlite3_column_bytes(st, c))) : std::string();
    }
    std::string error;

private:
    sqlite3_stmt* st = nullptr;
    int rc = SQLITE_OK;
    int last = SQLITE_OK;
};

Error DbError(sqlite3* db, const std::string& what)
{
    return MakeError(ErrorCode::IoError, what + ": " + sqlite3_errmsg(db));
}

const char* kSchemaV1 = R"SQL(
CREATE TABLE schema_version(version INTEGER NOT NULL);
CREATE TABLE meta(key TEXT PRIMARY KEY, value TEXT NOT NULL);
CREATE TABLE universe(id INTEGER PRIMARY KEY CHECK (id = 1), state BLOB NOT NULL);
CREATE TABLE team(id INTEGER PRIMARY KEY, source_id TEXT NOT NULL UNIQUE, name TEXT NOT NULL);
CREATE TABLE player(id INTEGER PRIMARY KEY, source_id TEXT NOT NULL UNIQUE, name TEXT NOT NULL,
                    team_id INTEGER REFERENCES team(id));
CREATE TABLE season(year INTEGER NOT NULL, league INTEGER NOT NULL, state BLOB NOT NULL, PRIMARY KEY (year, league));
CREATE TABLE game(id INTEGER PRIMARY KEY, year INTEGER NOT NULL, league INTEGER NOT NULL, date TEXT NOT NULL,
                  type INTEGER NOT NULL, round TEXT NOT NULL, series_game INTEGER NOT NULL, doubleheader INTEGER NOT NULL,
                  away_id INTEGER NOT NULL REFERENCES team(id), home_id INTEGER NOT NULL REFERENCES team(id),
                  away_runs INTEGER NOT NULL, home_runs INTEGER NOT NULL, tie INTEGER NOT NULL, innings INTEGER NOT NULL,
                  pitches INTEGER NOT NULL, duration REAL NOT NULL, usage BLOB NOT NULL, event_hash INTEGER NOT NULL,
                  events BLOB NOT NULL);
CREATE INDEX game_by_date ON game(year, date);
CREATE TABLE season_archive(year INTEGER NOT NULL, league INTEGER NOT NULL, champion_id INTEGER REFERENCES team(id),
                            data BLOB NOT NULL, PRIMARY KEY (year, league));
CREATE TABLE txn(id INTEGER PRIMARY KEY, date TEXT NOT NULL, type TEXT NOT NULL, content TEXT NOT NULL);
INSERT INTO schema_version(version) VALUES (1);
)SQL";

// 1 → 2 (5단계 M2): 선수 상태·스태프·부상 이력, 거래 열 확장, 상태 BLOB 형식 버전
const char* kMigration1To2 = R"SQL(
CREATE TABLE player_state(id INTEGER PRIMARY KEY, data BLOB NOT NULL);
CREATE TABLE staff(id INTEGER PRIMARY KEY, team_id INTEGER REFERENCES team(id), data BLOB NOT NULL);
CREATE TABLE injury(seq INTEGER PRIMARY KEY AUTOINCREMENT, player_id INTEGER NOT NULL, team_id INTEGER REFERENCES team(id),
                    injury TEXT NOT NULL, start TEXT NOT NULL, until TEXT NOT NULL, in_game INTEGER NOT NULL);
CREATE INDEX injury_by_player ON injury(player_id);
ALTER TABLE txn ADD COLUMN player_id INTEGER;
ALTER TABLE txn ADD COLUMN team_id INTEGER REFERENCES team(id);
ALTER TABLE txn ADD COLUMN team2_id INTEGER REFERENCES team(id);
ALTER TABLE txn ADD COLUMN value INTEGER NOT NULL DEFAULT 0;
CREATE INDEX txn_by_player ON txn(player_id);
INSERT OR IGNORE INTO meta(key, value) VALUES ('blob_version', '1');
)SQL";

Status Migrate1To2(Database& db)
{
    return db.Exec(kMigration1To2);
}

// 2 → 3 (5단계 M3): 경기 관중
const char* kMigration2To3 = R"SQL(
ALTER TABLE game ADD COLUMN attendance INTEGER NOT NULL DEFAULT 0;
)SQL";

Status Migrate2To3(Database& db)
{
    return db.Exec(kMigration2To3);
}

std::string EncodeUsage(const std::vector<match::PitcherUsage>& usage)
{
    ByteWriter w;
    auto v = usage;
    IoVector(w, v, [](ByteWriter& a, match::PitcherUsage& u) { Io(a, u); });
    return std::move(w.buf);
}

Result<std::vector<match::PitcherUsage>> DecodeUsage(const std::string& s)
{
    ByteReader r(s);
    std::vector<match::PitcherUsage> v;
    IoVector(r, v, [](ByteReader& a, match::PitcherUsage& u) { Io(a, u); });
    if (!r.Ok() || !r.AtEnd()) {
        return MakeError(ErrorCode::ParseError, "투수 사용 기록 손상");
    }
    return v;
}

Status ReadDeals(sqlite3* h, Date from, std::vector<Transaction>& out)
{
    Stmt q(h, "SELECT id, date, type, content, player_id, team_id, team2_id, value FROM txn WHERE date >= ? ORDER BY id");
    q.Text(1, from.ToString());
    while (q.Ok() && q.Step() == SQLITE_ROW) {
        Transaction t;
        t.id = static_cast<std::uint32_t>(q.ColInt(0));
        t.date = Date::Parse(q.ColText(1)).value_or(Date());
        const std::string type = q.ColText(2);
        for (int k = 0; k < static_cast<int>(TxnType::Count); ++k) {
            if (TxnTypeName(static_cast<TxnType>(k)) == type) {
                t.type = static_cast<TxnType>(k);
            }
        }
        t.note = q.ColText(3);

        const std::string pc = q.ColText(4);
        const std::string tc = q.ColText(5);
        const std::string t2c = q.ColText(6);
        if (!pc.empty()) {
            t.player = PlayerId(static_cast<std::uint32_t>(q.ColInt(4)));
        }
        if (!tc.empty()) {
            t.team = TeamId(static_cast<std::uint32_t>(q.ColInt(5)));
        }
        if (!t2c.empty()) {
            t.team2 = TeamId(static_cast<std::uint32_t>(q.ColInt(6)));
        }
        t.value = static_cast<int>(q.ColInt(7));
        out.push_back(std::move(t));
    }
    if (!q.Done()) {
        return DbError(h, "저장 파일 읽기 실패");
    }
    return Status();
}

Result<GameRecord> ReadGameRow(Stmt& q)
{
    GameRecord g;
    g.id = GameId(static_cast<std::uint32_t>(q.ColInt(0)));
    g.year = static_cast<int>(q.ColInt(1));
    g.league = static_cast<int>(q.ColInt(2));
    const auto d = Date::Parse(q.ColText(3));
    if (!d) {
        return MakeError(ErrorCode::ParseError, "경기 날짜 손상");
    }
    g.date = *d;
    g.type = static_cast<league::GameType>(q.ColInt(4));
    g.roundId = q.ColText(5);
    g.seriesGame = static_cast<int>(q.ColInt(6));
    g.doubleheader = static_cast<int>(q.ColInt(7));
    g.away = TeamId(static_cast<std::uint32_t>(q.ColInt(8)));
    g.home = TeamId(static_cast<std::uint32_t>(q.ColInt(9)));
    g.awayRuns = static_cast<int>(q.ColInt(10));
    g.homeRuns = static_cast<int>(q.ColInt(11));
    g.tie = q.ColInt(12) != 0;
    g.innings = static_cast<int>(q.ColInt(13));
    g.totalPitches = static_cast<int>(q.ColInt(14));
    g.durationMin = q.ColReal(15);
    auto usage = DecodeUsage(q.ColBlob(16));
    if (!usage) {
        return usage.GetError();
    }
    g.usage = std::move(usage).Value();
    g.eventHash = static_cast<std::uint64_t>(q.ColInt(17));
    g.eventBlob = q.ColBlob(18);
    g.attendance = static_cast<int>(q.ColInt(19));
    return g;
}

constexpr const char* kGameColumns = "id, year, league, date, type, round, series_game, doubleheader, away_id, home_id, "
                                     "away_runs, home_runs, tie, innings, pitches, duration, usage, event_hash, events, "
                                     "attendance";

} // namespace

// ---------- Database ----------

Result<std::unique_ptr<Database>> Database::Open(const std::filesystem::path& file, bool create)
{
    std::unique_ptr<Database> d(new Database());
    const int flags = SQLITE_OPEN_READWRITE | (create ? SQLITE_OPEN_CREATE : 0);
    const std::string path = file.u8string().empty() ? std::string() : std::string(
        reinterpret_cast<const char*>(file.u8string().c_str()));
    if (sqlite3_open_v2(path.c_str(), &d->db, flags, nullptr) != SQLITE_OK) {
        const std::string msg = d->db ? sqlite3_errmsg(d->db) : "열 수 없음";
        return MakeError(ErrorCode::IoError, "저장 파일 열기 실패 (" + path + "): " + msg);
    }
    if (auto st = d->Exec("PRAGMA foreign_keys = ON;"); !st) {
        return st.GetError();
    }
    return d;
}

Database::~Database()
{
    sqlite3_close(db);
}

Status Database::Exec(const std::string& sql)
{
    char* err = nullptr;
    if (sqlite3_exec(db, sql.c_str(), nullptr, nullptr, &err) != SQLITE_OK) {
        std::string msg = err ? err : "?";
        sqlite3_free(err);
        return MakeError(ErrorCode::IoError, "SQL 실행 실패: " + msg);
    }
    return Status::Success();
}

Result<int> Database::SchemaVersion()
{
    Stmt q(db, "SELECT version FROM schema_version");
    if (!q.Ok()) {
        return MakeError(ErrorCode::ValidationError, "저장 파일이 아님 (schema_version 없음)");
    }
    if (q.Step() != SQLITE_ROW) {
        return MakeError(ErrorCode::ValidationError, "schema_version 비어 있음");
    }
    return static_cast<int>(q.ColInt(0));
}

const std::vector<Migration>& Migrations()
{
    static const std::vector<Migration> list = {
        {1, "선수 상태·스태프·부상 테이블, 거래 열 확장 (5단계 M2)", &Migrate1To2},
        {2, "경기 관중 열 (5단계 M3)", &Migrate2To3},
    };
    return list;
}

Status RunMigrations(Database& db, int targetVersion, const std::vector<Migration>& migrations)
{
    auto v = db.SchemaVersion();
    if (!v) {
        return v.GetError();
    }
    int version = v.Value();
    if (version > targetVersion) {
        return MakeError(ErrorCode::ValidationError, "저장 파일 스키마(" + std::to_string(version) +
                                                         ")가 프로그램(" + std::to_string(targetVersion) + ")보다 새 버전");
    }
    if (version == targetVersion) {
        return Status::Success();
    }
    if (auto st = db.Exec("BEGIN IMMEDIATE;"); !st) {
        return st;
    }
    while (version < targetVersion) {
        const Migration* m = nullptr;
        for (const Migration& x : migrations) {
            m = x.fromVersion == version ? &x : m;
        }
        if (m == nullptr || m->apply == nullptr) {
            (void)db.Exec("ROLLBACK;");
            return MakeError(ErrorCode::NotFound, "마이그레이션 없음: 버전 " + std::to_string(version));
        }
        if (auto st = m->apply(db); !st) {
            (void)db.Exec("ROLLBACK;");
            return MakeError(ErrorCode::Internal, "마이그레이션 " + std::to_string(version) + " 실패: " +
                                                      st.GetError().message);
        }
        ++version;
        if (auto st = db.Exec("UPDATE schema_version SET version = " + std::to_string(version) + ";"); !st) {
            (void)db.Exec("ROLLBACK;");
            return st;
        }
    }
    return db.Exec("COMMIT;");
}

// 구장만 바꾼 자료는 같은 세계로 본다 (world): 구장 파일과 구단의 홈구장 줄을 빼고 센다.
// 새 구장은 stadiums.json 끝에만 덧붙여야 한다 (저장된 경기는 구장을 순서 번호로 적는다)
static std::uint64_t HashPack(const std::filesystem::path& packDir, bool keepCr, bool world = false)
{
    std::vector<std::filesystem::path> files;
    std::error_code ec;
    for (const auto& e : std::filesystem::directory_iterator(packDir, ec)) {
        if (e.is_regular_file() && e.path().extension() == ".json") {
            files.push_back(e.path());
        }
    }
    std::sort(files.begin(), files.end());
    std::uint64_t h = 0;
    for (const auto& f : files) {
        std::ifstream in(f, std::ios::binary);
        std::stringstream ss;
        ss << in.rdbuf();
        const std::string name = f.filename().string();
        if (world && name == "stadiums.json") {
            continue;
        }
        h = random::Mix64(h ^ random::Fnv1a64(name));
        std::string text = ss.str();
        // 줄바꿈 형식만 다른 사본(git 체크아웃)은 같은 자료로 본다
        if (!keepCr) {
            text.erase(std::remove(text.begin(), text.end(), static_cast<char>(13)), text.end());
        }
        if (world && name == "teams.json") {
            std::string kept;
            for (std::size_t at = 0; at < text.size();) {
                const std::size_t end = std::min(text.find(static_cast<char>(10), at), text.size() - 1) + 1;
                const std::string_view line = std::string_view(text).substr(at, end - at);
                if (line.find("\"homeStadium\"") == std::string_view::npos) {
                    kept += line;
                }
                at = end;
            }
            text = std::move(kept);
        }
        h = random::Mix64(h ^ random::Fnv1a64(text));
    }
    return h;
}

std::uint64_t PackWorldHash(const std::filesystem::path& packDir)
{
    return HashPack(packDir, false, true);
}

// 구장만 다른 팩으로 만든 저장인가. pack_world_hash 를 적기 전(2026-12-17 이전)의 저장은 그때 팩의 해시로 알아본다
static bool SameWorld(const std::filesystem::path& packDir, const std::string& packHash, const std::string& worldHash)
{
    const std::uint64_t now = PackWorldHash(packDir);
    if (!worldHash.empty()) {
        return worldHash == std::to_string(now);
    }
    constexpr std::uint64_t kWorld2026 = 4639666410815364214ULL;
    static const char* const kPacks2026[] = {"17865505170180781364", "11368258677656655927", "9281583874334045361", "498205563823014619", "11266650647349759394"};
    return now == kWorld2026 && std::find(std::begin(kPacks2026), std::end(kPacks2026), packHash) != std::end(kPacks2026);
}

std::uint64_t PackContentHash(const std::filesystem::path& packDir)
{
    return HashPack(packDir, false);
}

// ---------- 저장 ----------

static void RotateBackups(const std::filesystem::path& file, int n)
{
    std::error_code ec;
    if (n <= 0 || !std::filesystem::exists(file, ec)) {
        return;
    }
    auto bak = [&](int i) {
        std::filesystem::path p = file;
        p += ".bak" + std::to_string(i);
        return p;
    };
    std::filesystem::remove(bak(n), ec);
    for (int i = n - 1; i >= 1; --i) {
        if (std::filesystem::exists(bak(i), ec)) {
            std::filesystem::rename(bak(i), bak(i + 1), ec);
        }
    }
    std::filesystem::copy_file(file, bak(1), std::filesystem::copy_options::overwrite_existing, ec);
}

Status SaveUniverse(Universe& u, const std::filesystem::path& file, const SaveOptions& opt)
{
#pragma warning(suppress : 4996)
    const bool prof = std::getenv("KBU_PROF") != nullptr;
    auto tp = std::chrono::steady_clock::now();
    auto lap = [&](const char* what) { if (prof) { const auto n = std::chrono::steady_clock::now(); std::fprintf(stderr, "[save] %s %.2fs\n", what, std::chrono::duration<double>(n - tp).count()); tp = n; } };
    const bool exists = std::filesystem::exists(file);
    if (exists) {
        RotateBackups(file, opt.backups);
    }
    auto dbr = Database::Open(file, true);
    if (!dbr) {
        return dbr.GetError();
    }
    Database& db = *dbr.Value();
    sqlite3* h = db.Handle();
    if (!exists) {
        if (auto st = db.Exec(kSchemaV1); !st) {
            return st;
        }
        if (auto st = RunMigrations(db, kSchemaVersion, Migrations()); !st) {
            return st;
        }
    } else {
        auto v = db.SchemaVersion();
        if (!v) {
            return v.GetError();
        }
        if (v.Value() != kSchemaVersion) {
            return MakeError(ErrorCode::ValidationError, "저장 파일 스키마 버전 불일치 (불러온 뒤 저장하세요)");
        }
    }
    lap("open");
    UniverseState& s = u.MutableState();
    const data::LoadedPack& pack = u.Pack();
    if (auto st = db.Exec("BEGIN IMMEDIATE;"); !st) {
        return st;
    }
    auto fail = [&](const std::string& what) -> Status {
        Error e = DbError(h, what);
        (void)db.Exec("ROLLBACK;");
        return e;
    };
    // 메타
    {
        Stmt q(h, "INSERT OR REPLACE INTO meta(key, value) VALUES (?, ?)");
        const std::pair<std::string, std::string> kv[] = {
            {"pack_dir", std::filesystem::absolute(u.PackDir()).string()},
            {"pack_id", pack.manifest.packId},
            {"pack_version", pack.manifest.version},
            {"pack_hash", std::to_string(PackContentHash(u.PackDir()))},
            {"pack_world_hash", std::to_string(PackWorldHash(u.PackDir()))},
            {"seed", std::to_string(s.seed)},
            {"date", s.date.ToString()},
            {"phase", std::string(PhaseName(s.phase))},
            {"year", std::to_string(s.year)},
            {"blob_version", std::to_string(kBlobVersion)},
            {"user_team", s.users.empty() ? std::string() : pack.GetTeam(s.users.front().team).nameKo},
        };
        for (const auto& [k, v] : kv) {
            q.Text(1, k);
            q.Text(2, v);
            if (q.Step() != SQLITE_DONE) {
                return fail("meta");
            }
            q.Reset();
        }
    }
    // 구단·선수 (식별 정보 + 선수 상태 전체: 능력치·생애·이력)
    {
        Stmt q(h, "INSERT INTO team(id, source_id, name) VALUES (?, ?, ?) "
                  "ON CONFLICT(id) DO UPDATE SET source_id = excluded.source_id, name = excluded.name");
        for (const auto& t : pack.teams) {
            q.Int(1, t.id.value);
            q.Text(2, t.sourceId);
            q.Text(3, t.nameKo);
            if (q.Step() != SQLITE_DONE) {
                return fail("team");
            }
            q.Reset();
        }
        // 삭제 후 삽입(REPLACE)은 외래 키 검사로 거래·부상 표 전체를 훑는다 → UPSERT
        Stmt p(h, "INSERT INTO player(id, source_id, name, team_id) VALUES (?, ?, ?, ?) "
                  "ON CONFLICT(id) DO UPDATE SET source_id = excluded.source_id, name = excluded.name, "
                  "team_id = excluded.team_id");
        Stmt ps(h, "INSERT INTO player_state(id, data) VALUES (?, ?) ON CONFLICT(id) DO UPDATE SET data = excluded.data");
        for (std::size_t i = 0; i < pack.players.size(); ++i) {
            const auto& pl = pack.players[i];
            const Person& person = s.people[i];
            p.Int(1, static_cast<std::int64_t>(i));
            p.Text(2, pl.sourceId);
            p.Text(3, pl.nameKo);
            if (person.org.IsValid()) {
                p.Int(4, person.org.value);
            } else {
                p.Null(4);
            }
            if (p.Step() != SQLITE_DONE) {
                return fail("player");
            }
            p.Reset();
            PlayerRow row{pl, person};
            ps.Int(1, static_cast<std::int64_t>(i));
            ps.Blob(2, ToBlob(row));
            if (ps.Step() != SQLITE_DONE) {
                return fail("player_state");
            }
            ps.Reset();
        }
    }
    lap("players");
    // 스태프 (교체)
    {
        if (auto st = db.Exec("DELETE FROM staff;"); !st) {
            (void)db.Exec("ROLLBACK;");
            return st;
        }
        Stmt q(h, "INSERT INTO staff(id, team_id, data) VALUES (?, ?, ?)");
        for (Staff& st : s.staff) {
            q.Int(1, st.id);
            if (st.team.IsValid()) {
                q.Int(2, st.team.value);
            } else {
                q.Null(2);
            }
            q.Blob(3, ToBlob(st));
            if (q.Step() != SQLITE_DONE) {
                return fail("staff");
            }
            q.Reset();
        }
    }
    lap("staff");
    // 거래·부상 (추가만)
    {
        Stmt q(h, "INSERT INTO txn(id, date, type, content, player_id, team_id, team2_id, value) "
                  "VALUES (?, ?, ?, ?, ?, ?, ?, ?)");
        for (const Transaction& t : s.txns) {
            if (t.id < s.savedTxnId) {
                continue;
            }
            q.Int(1, t.id);
            q.Text(2, t.date.ToString());
            q.Text(3, std::string(TxnTypeName(t.type)));
            q.Text(4, t.note);
            auto idOrNull = [&](int col, std::uint32_t v, bool valid) {
                if (valid) {
                    q.Int(col, v);
                } else {
                    q.Null(col);
                }
            };
            idOrNull(5, t.player.value, t.player.IsValid());
            idOrNull(6, t.team.value, t.team.IsValid());
            idOrNull(7, t.team2.value, t.team2.IsValid());
            q.Int(8, t.value);
            if (q.Step() != SQLITE_DONE) {
                return fail("txn");
            }
            q.Reset();
        }
        Stmt inj(h, "INSERT INTO injury(player_id, team_id, injury, start, until, in_game) VALUES (?, ?, ?, ?, ?, ?)");
        for (std::size_t k = s.savedInjuries; k < s.injuryLog.size(); ++k) {
            const InjuryRecord& r = s.injuryLog[k];
            inj.Int(1, r.player.value);
            if (r.team.IsValid()) {
                inj.Int(2, r.team.value);
            } else {
                inj.Null(2);
            }
            inj.Text(3, r.def >= 0 && static_cast<std::size_t>(r.def) < pack.injuries.size()
                            ? pack.injuries[static_cast<std::size_t>(r.def)].id
                            : std::string("?"));
            inj.Text(4, r.start.ToString());
            inj.Text(5, r.until.ToString());
            inj.Int(6, r.inGame ? 1 : 0);
            if (inj.Step() != SQLITE_DONE) {
                return fail("injury");
            }
            inj.Reset();
        }
    }
    lap("txn");
    // 핵심 상태 (저장 위치 표시를 먼저 갱신: 불러온 뒤 같은 거래를 다시 쓰지 않게)
    const std::uint32_t prevSavedTxn = s.savedTxnId;
    s.savedTxnId = s.nextTxnId;
    {
        Stmt q(h, "INSERT OR REPLACE INTO universe(id, state) VALUES (1, ?)");
        ByteWriter w;
        IoCore(w, s);
        q.Blob(1, Compress(w.buf));
        if (q.Step() != SQLITE_DONE) {
            s.savedTxnId = prevSavedTxn;
            return fail("universe");
        }
    }
    lap("core");
    // 이번 시즌 상태
    {
        Stmt q(h, "INSERT OR REPLACE INTO season(year, league, state) VALUES (?, ?, ?)");
        for (LeagueSeason& ls : s.seasons) {
            q.Int(1, ls.year);
            q.Int(2, ls.league);
            q.Blob(3, ToBlob(ls));
            if (q.Step() != SQLITE_DONE) {
                return fail("season");
            }
            q.Reset();
        }
    }
    lap("season");
    // 경기 (추가만)
    {
        // 경기 ID 는 편성 순서라 우천 재편성 경기는 작은 ID 로 나중에 치러진다 → 저장된 ID 집합과 대조
        std::set<std::uint32_t> saved;
        {
            int minYear = s.year;
            for (const GameRecord& g : s.games) {
                minYear = std::min(minYear, g.year);
            }
            Stmt ids(h, "SELECT id FROM game WHERE year >= ?");
            ids.Int(1, minYear);
            while (ids.Step() == SQLITE_ROW) {
                saved.insert(static_cast<std::uint32_t>(ids.ColInt(0)));
            }
        }
        Stmt q(h, (std::string("INSERT INTO game(") + kGameColumns +
                   ") VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?)")
                      .c_str());
        for (const GameRecord& g : s.games) {
            if (saved.count(g.id.value) != 0) {
                continue;
            }
            q.Int(1, g.id.value);
            q.Int(2, g.year);
            q.Int(3, g.league);
            q.Text(4, g.date.ToString());
            q.Int(5, static_cast<int>(g.type));
            q.Text(6, g.roundId);
            q.Int(7, g.seriesGame);
            q.Int(8, g.doubleheader);
            q.Int(9, g.away.value);
            q.Int(10, g.home.value);
            q.Int(11, g.awayRuns);
            q.Int(12, g.homeRuns);
            q.Int(13, g.tie ? 1 : 0);
            q.Int(14, g.innings);
            q.Int(15, g.totalPitches);
            q.Real(16, g.durationMin);
            q.Blob(17, EncodeUsage(g.usage));
            q.Int(18, static_cast<std::int64_t>(g.eventHash));
            q.Blob(19, g.eventBlob);
            q.Int(20, g.attendance);
            if (q.Step() != SQLITE_DONE) {
                return fail("game");
            }
            q.Reset();
        }
    }
    lap("games");
    // 끝난 시즌 보관
    {
        std::set<std::pair<int, int>> have;
        {
            Stmt e(h, "SELECT year, league FROM season_archive");
            while (e.Step() == SQLITE_ROW) {
                have.insert({static_cast<int>(e.ColInt(0)), static_cast<int>(e.ColInt(1))});
            }
        }
        Stmt q(h, "INSERT INTO season_archive(year, league, champion_id, data) VALUES (?, ?, ?, ?)");
        for (SeasonArchive& a : s.archives) {
            if (have.count({a.year, a.league}) != 0) {
                continue; // 보관 기록은 바뀌지 않는다
            }
            q.Int(1, a.year);
            q.Int(2, a.league);
            if (a.champion.IsValid()) {
                q.Int(3, a.champion.value);
            } else {
                q.Null(3);
            }
            q.Blob(4, ToBlob(a));
            if (q.Step() != SQLITE_DONE) {
                return fail("season_archive");
            }
            q.Reset();
        }
    }
    lap("archive");
    if (auto st = db.Exec("COMMIT;"); !st) {
        (void)db.Exec("ROLLBACK;");
        s.savedTxnId = prevSavedTxn;
        return st;
    }
    // 저장된 지난 시즌 경기·거래·부상은 메모리에서 내린다
    s.games.erase(std::remove_if(s.games.begin(), s.games.end(), [&](const GameRecord& g) { return g.year < s.year; }),
                  s.games.end());
    s.txns.erase(std::remove_if(s.txns.begin(), s.txns.end(), [&](const Transaction& t) { return t.date.Year() < s.year; }),
                 s.txns.end());
    s.injuryLog.erase(std::remove_if(s.injuryLog.begin(), s.injuryLog.end(),
                                     [&](const InjuryRecord& r) { return r.start.Year() < s.year; }),
                      s.injuryLog.end());
    s.savedInjuries = s.injuryLog.size();
    return Status::Success();
}

// ---------- 불러오기 ----------

static Result<std::string> MetaValue(sqlite3* h, const char* key)
{
    Stmt q(h, "SELECT value FROM meta WHERE key = ?");
    q.Text(1, key);
    if (q.Step() != SQLITE_ROW) {
        return MakeError(ErrorCode::ValidationError, std::string("meta 누락: ") + key);
    }
    return q.ColText(0);
}

Result<SaveInfo> PeekSave(const std::filesystem::path& file)
{
    if (!std::filesystem::exists(file)) {
        return MakeError(ErrorCode::NotFound, "저장 파일 없음");
    }
    auto dbr = Database::Open(file, false);
    if (!dbr) {
        return dbr.GetError();
    }
    sqlite3* h = dbr.Value()->Handle();
    auto date = MetaValue(h, "date");
    if (!date) {
        return date.GetError();
    }
    SaveInfo out;
    out.date = date.Value();
    if (auto team = MetaValue(h, "user_team"); team) { // 예전 저장에는 없다
        out.team = team.Value();
    }
    return out;
}

Result<std::unique_ptr<Universe>> LoadUniverse(const std::filesystem::path& file, const LoadOptions& opt)
{
    if (!std::filesystem::exists(file)) {
        return MakeError(ErrorCode::NotFound, "저장 파일 없음: " + file.string());
    }
    auto dbr = Database::Open(file, false);
    if (!dbr) {
        return dbr.GetError();
    }
    Database& db = *dbr.Value();
    sqlite3* h = db.Handle();
    if (auto st = RunMigrations(db, kSchemaVersion, Migrations()); !st) {
        return st.GetError();
    }
    auto packDirText = MetaValue(h, "pack_dir");
    auto packHashText = MetaValue(h, "pack_hash");
    if (!packDirText || !packHashText) {
        return MakeError(ErrorCode::ValidationError, "저장 파일 meta 손상");
    }
    const std::filesystem::path packDir = opt.packDir.empty() ? std::filesystem::path(packDirText.Value()) : opt.packDir;
    if (!opt.allowPackChange && std::to_string(PackContentHash(packDir)) != packHashText.Value() &&
        std::to_string(HashPack(packDir, true)) != packHashText.Value() && // 예전 저장은 줄바꿈까지 셌다
        !SameWorld(packDir, packHashText.Value(), [&] { auto v = MetaValue(h, "pack_world_hash"); return v ? v.Value() : std::string(); }())) {
        return MakeError(ErrorCode::ValidationError,
                         "데이터 팩 내용이 저장 당시와 다름 (" + packDir.string() + "). 결과 재현이 깨질 수 있음");
    }
    // 상태 BLOB 형식 (스키마 1 에서 올라온 파일은 다음 저장 전까지 1)
    int blobVersion = 1;
    if (auto bv = MetaValue(h, "blob_version"); bv) {
        blobVersion = std::atoi(bv.Value().c_str());
    }
    if (blobVersion < 1 || blobVersion > kBlobVersion) {
        return MakeError(ErrorCode::ValidationError, "지원하지 않는 상태 형식: " + std::to_string(blobVersion));
    }
    struct BlobVersionScope
    {
        explicit BlobVersionScope(int v) { g_blobVersion = v; }
        ~BlobVersionScope() { g_blobVersion = kBlobVersion; }
    } scope(blobVersion);
    UniverseState s;
    {
        Stmt q(h, "SELECT state FROM universe WHERE id = 1");
        if (q.Step() != SQLITE_ROW) {
            return MakeError(ErrorCode::ValidationError, "universe 상태 없음");
        }
        auto raw = Decompress(q.ColBlob(0));
        if (!raw) {
            return raw.GetError();
        }
        ByteReader r(raw.Value());
        IoCore(r, s);
        if (!r.Ok() || !r.AtEnd()) {
            return MakeError(ErrorCode::ParseError, "universe 상태 손상");
        }
    }
    {
        Stmt q(h, "SELECT state FROM season WHERE year = ? ORDER BY league");
        q.Int(1, s.year);
        while (q.Step() == SQLITE_ROW) {
            LeagueSeason ls;
            if (auto st = FromBlob(q.ColBlob(0), ls, "season"); !st) {
                return st.GetError();
            }
            if (blobVersion < 2) { // M1: 1군 리그 하나, 단계는 유니버스 단계
                ls.phase = s.phase;
                ls.seasonHash = s.seasonHash;
            }
            s.seasons.push_back(std::move(ls));
        }
        if (!q.Done()) {
            return DbError(h, "저장 파일 읽기 실패");
        }
    }
    {
        Stmt q(h, (std::string("SELECT ") + kGameColumns + " FROM game WHERE year = ? ORDER BY id").c_str());
        q.Int(1, s.year);
        while (q.Step() == SQLITE_ROW) {
            auto g = ReadGameRow(q);
            if (!g) {
                return g.GetError();
            }
            s.games.push_back(std::move(g).Value());
        }
        if (!q.Done()) {
            return DbError(h, "저장 파일 읽기 실패");
        }
    }
    {
        Stmt q(h, "SELECT data FROM season_archive ORDER BY year, league");
        while (q.Step() == SQLITE_ROW) {
            SeasonArchive a;
            if (auto st = FromBlob(q.ColBlob(0), a, "season_archive"); !st) {
                return st.GetError();
            }
            s.archives.push_back(std::move(a));
        }
        if (!q.Done()) {
            return DbError(h, "저장 파일 읽기 실패");
        }
    }
    // 선수 상태 (스키마 1 파일에는 없음 → 팩에서 만든다)
    std::vector<domain::Player> players;
    {
        Stmt q(h, "SELECT id, data FROM player_state ORDER BY id");
        while (q.Ok() && q.Step() == SQLITE_ROW) {
            PlayerRow row;
            if (auto st = FromBlob(q.ColBlob(1), row, "player_state"); !st) {
                return st.GetError();
            }
            if (static_cast<std::int64_t>(players.size()) != q.ColInt(0)) {
                return MakeError(ErrorCode::ValidationError, "player_state ID 불연속");
            }
            players.push_back(std::move(row.player));
            s.people.push_back(std::move(row.person));
        }
        if (!q.Done()) {
            return DbError(h, "저장 파일 읽기 실패");
        }
    }
    {
        Stmt q(h, "SELECT data FROM staff ORDER BY id");
        while (q.Ok() && q.Step() == SQLITE_ROW) {
            Staff st;
            if (auto r = FromBlob(q.ColBlob(0), st, "staff"); !r) {
                return r.GetError();
            }
            s.staff.push_back(std::move(st));
        }
        if (!q.Done()) {
            return DbError(h, "저장 파일 읽기 실패");
        }
    }
    // 이번 시즌 거래·부상
    {
        if (const Status st = ReadDeals(h, Date::FromYmd(s.year, 1, 1), s.txns); !st) {
            return st.GetError();
        }
        Stmt i(h, "SELECT player_id, team_id, injury, start, until, in_game FROM injury WHERE start >= ? ORDER BY seq");
        i.Text(1, Date::FromYmd(s.year, 1, 1).ToString());
        while (i.Ok() && i.Step() == SQLITE_ROW) {
            InjuryRecord r;
            r.player = PlayerId(static_cast<std::uint32_t>(i.ColInt(0)));
            if (!i.ColText(1).empty()) {
                r.team = TeamId(static_cast<std::uint32_t>(i.ColInt(1)));
            }
            r.defId = i.ColText(2); // 팩 색인은 FromState 에서 해석
            r.start = Date::Parse(i.ColText(3)).value_or(Date());
            r.until = Date::Parse(i.ColText(4)).value_or(Date());
            r.inGame = i.ColInt(5) != 0;
            s.injuryLog.push_back(std::move(r));
        }
        if (!i.Done()) {
            return DbError(h, "저장 파일 읽기 실패");
        }
        s.savedInjuries = s.injuryLog.size();
        if (blobVersion < 2) {
            s.nextTxnId = 0;
            for (const Transaction& t : s.txns) {
                s.nextTxnId = std::max(s.nextTxnId, t.id + 1);
            }
            s.savedTxnId = s.nextTxnId;
        }
    }
    return Universe::FromState(packDir, std::move(s), std::move(players));
}

Result<GameRecord> LoadGame(const std::filesystem::path& file, GameId id)
{
    auto dbr = Database::Open(file, false);
    if (!dbr) {
        return dbr.GetError();
    }
    Stmt q(dbr.Value()->Handle(), (std::string("SELECT ") + kGameColumns + " FROM game WHERE id = ?").c_str());
    q.Int(1, id.value);
    if (q.Step() != SQLITE_ROW) {
        return MakeError(ErrorCode::NotFound, "경기 없음: " + std::to_string(id.value));
    }
    return ReadGameRow(q);
}

Result<std::vector<Transaction>> LoadDeals(const std::filesystem::path& file, Date from)
{
    auto dbr = Database::Open(file, false);
    if (!dbr) {
        return dbr.GetError();
    }
    std::vector<Transaction> out;
    if (const Status st = ReadDeals(dbr.Value()->Handle(), from, out); !st) {
        return st.GetError();
    }
    return out;
}

std::vector<std::string> CheckDatabase(const std::filesystem::path& file, bool full)
{
    std::vector<std::string> out;
    auto dbr = Database::Open(file, false);
    if (!dbr) {
        out.push_back(dbr.GetError().message);
        return out;
    }
    sqlite3* h = dbr.Value()->Handle();
    {
        Stmt q(h, "PRAGMA integrity_check");
        while (q.Step() == SQLITE_ROW) {
            const std::string r = q.ColText(0);
            if (r != "ok") {
                out.push_back("SQLite integrity: " + r);
            }
        }
    }
    {
        Stmt q(h, "PRAGMA foreign_key_check");
        while (q.Step() == SQLITE_ROW) {
            out.push_back("외래 키 위반: " + q.ColText(0) + " rowid " + std::to_string(q.ColInt(1)));
        }
    }
    if (full) {
        Stmt q(h, (std::string("SELECT ") + kGameColumns + " FROM game ORDER BY id").c_str());
        while (q.Step() == SQLITE_ROW) {
            auto g = ReadGameRow(q);
            if (!g) {
                out.push_back(g.GetError().message);
                continue;
            }
            auto ev = UnpackEvents(g.Value().eventBlob);
            if (!ev) {
                out.push_back("경기 " + std::to_string(g.Value().id.value) + " 이벤트 손상: " + ev.GetError().message);
            } else if (match::EventHash(ev.Value()) != g.Value().eventHash) {
                out.push_back("경기 " + std::to_string(g.Value().id.value) + " 이벤트 해시 불일치");
            }
        }
    }
    return out;
}

} // namespace kbu::persist
