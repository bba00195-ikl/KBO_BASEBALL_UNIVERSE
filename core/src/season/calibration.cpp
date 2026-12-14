#include "kbu/season/calibration.hpp"

#include <yyjson.h>

#include <cmath>
#include <cstdio>
#include <fstream>
#include <sstream>

namespace kbu::season {

Result<CalibrationTargets> LoadCalibrationTargets(const std::filesystem::path& path)
{
    std::ifstream in(path, std::ios::binary);
    if (!in) {
        return MakeError(ErrorCode::IoError, "파일을 열 수 없음: " + path.string());
    }
    std::ostringstream buf;
    buf << in.rdbuf();
    const std::string text = buf.str();
    yyjson_doc* doc = yyjson_read(text.data(), text.size(), YYJSON_READ_NOFLAG);
    if (doc == nullptr) {
        return MakeError(ErrorCode::ParseError, "목표 파일 JSON 파싱 실패: " + path.string());
    }
    CalibrationTargets t;
    yyjson_val* root = yyjson_doc_get_root(doc);
    if (yyjson_val* s = yyjson_obj_get(root, "season"); yyjson_is_str(s)) {
        t.season = yyjson_get_str(s);
    }
    if (yyjson_val* s = yyjson_obj_get(root, "source"); yyjson_is_str(s)) {
        t.source = yyjson_get_str(s);
    }
    yyjson_val* metrics = yyjson_obj_get(root, "metrics");
    if (!yyjson_is_obj(metrics)) {
        yyjson_doc_free(doc);
        return MakeError(ErrorCode::ValidationError, "metrics 객체가 없음");
    }
    yyjson_obj_iter it = yyjson_obj_iter_with(metrics);
    yyjson_val* key = nullptr;
    while ((key = yyjson_obj_iter_next(&it)) != nullptr) {
        yyjson_val* v = yyjson_obj_iter_get_val(key);
        yyjson_val* value = yyjson_obj_get(v, "value");
        yyjson_val* tol = yyjson_obj_get(v, "tol");
        if (!yyjson_is_num(value) || !yyjson_is_num(tol)) {
            const std::string k = yyjson_get_str(key);
            yyjson_doc_free(doc);
            return MakeError(ErrorCode::ValidationError, "metrics." + k + ": value·tol 숫자 필요");
        }
        CalibrationTarget m;
        m.key = yyjson_get_str(key);
        m.value = yyjson_get_num(value);
        m.tol = yyjson_get_num(tol);
        m.assumed = yyjson_get_bool(yyjson_obj_get(v, "assumed"));
        t.metrics.push_back(m);
    }
    yyjson_doc_free(doc);
    return t;
}

bool MetricValue(const LeagueTotals& t, const std::string& key, double& out)
{
    const auto d = [](long long v) { return static_cast<double>(v); };
    const double tg = 2.0 * d(t.games);
    const double pa = d(t.pa);
    const double ab = d(t.ab);
    if (t.games == 0 || pa == 0.0 || ab == 0.0) {
        return false;
    }
    const double bbAll = d(t.bb + t.ibb);
    if (key == "runsPerTeamGame") out = d(t.runs) / tg;
    else if (key == "avg") out = d(t.h) / ab;
    else if (key == "obp") out = (d(t.h) + bbAll + d(t.hbp)) / (ab + bbAll + d(t.hbp) + d(t.sf));
    else if (key == "slg") out = d(t.h + t.d2 + 2 * t.d3 + 3 * t.hr) / ab;
    else if (key == "babip") out = d(t.h - t.hr) / d(t.ab - t.so - t.hr + t.sf);
    else if (key == "kPct") out = 100.0 * d(t.so) / pa;
    else if (key == "bbPct") out = 100.0 * bbAll / pa;
    else if (key == "hbpPct") out = 100.0 * d(t.hbp) / pa;
    else if (key == "hrPct") out = 100.0 * d(t.hr) / pa;
    else if (key == "doublesPerTeamGame") out = d(t.d2) / tg;
    else if (key == "triplesPerTeamGame") out = d(t.d3) / tg;
    else if (key == "sbPerTeamGame") out = d(t.sb) / tg;
    else if (key == "sbPct") out = t.sb + t.cs > 0 ? 100.0 * d(t.sb) / d(t.sb + t.cs) : 0.0;
    else if (key == "errorsPerTeamGame") out = d(t.errors) / tg;
    else if (key == "gidpPerTeamGame") out = d(t.gidp) / tg;
    else if (key == "sacBuntPerTeamGame") out = d(t.sh) / tg;
    else if (key == "era") out = t.outs > 0 ? 27.0 * d(t.er) / d(t.outs) : 0.0;
    else if (key == "tiePct") out = 100.0 * d(t.ties) / d(t.games);
    else if (key == "pitchesPerPa") out = d(t.pitches) / pa;
    else if (key == "gameMinutes") out = t.minutes / d(t.games);
    else return false;
    return true;
}

std::vector<CalibrationRow> CompareToTargets(const LeagueTotals& t, const CalibrationTargets& targets)
{
    std::vector<CalibrationRow> rows;
    for (const auto& m : targets.metrics) {
        CalibrationRow r;
        r.target = m;
        r.known = MetricValue(t, m.key, r.sim);
        r.within = r.known && std::abs(r.sim - m.value) <= m.tol + 1e-12;
        rows.push_back(r);
    }
    return rows;
}

std::string RenderCalibrationTable(const std::vector<CalibrationRow>& rows)
{
    std::string out = "지표                     시뮬     목표     차이   허용    판정\n";
    int pass = 0;
    for (const auto& r : rows) {
        char buf[256];
        std::snprintf(buf, sizeof(buf), "%-22s %8.3f %8.3f %+7.3f %6.3f   %s%s\n", r.target.key.c_str(), r.sim,
                      r.target.value, r.sim - r.target.value, r.target.tol,
                      !r.known ? "알수없음" : (r.within ? "통과" : "미달"), r.target.assumed ? " (목표 가정값)" : "");
        out += buf;
        pass += r.within ? 1 : 0;
    }
    char tail[96];
    std::snprintf(tail, sizeof(tail), "통과 %d / %zu\n", pass, rows.size());
    out += tail;
    return out;
}

} // namespace kbu::season
