// 4.1894 The GM survey behind Blizzard_GMSurveyUI (GMSurveyFrame): the questions and answers of
// the client's GMSurvey* tables, and the CMSG_GMSURVEY_SUBMIT body parsed the way AzerothCore
// WorldSession::HandleGMSurveySubmit reads it. Synthetic tables first, then the user's own.
// This drives the API GMSurveyFrame calls, not the original frame (its Lua is not in the repository).
#include "game/gm_survey.hpp"
#include "pipeline/dbc_loader.hpp"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>
#include <memory>
#include <string>
#include <variant>
#include <vector>

using wowee::game::GmSurvey;
using wowee::pipeline::DBCFile;

namespace {
int failures = 0;
void check(bool ok, const char* what) {
    std::printf("%s %s\n", ok ? "PASS" : "FAIL", what);
    if (!ok) ++failures;
}
using Field = std::variant<int64_t, std::string>;
std::unique_ptr<DBCFile> makeDbc(uint32_t fields, const std::vector<std::vector<Field>>& rows) {
    std::vector<uint8_t> strings{0};
    std::vector<uint32_t> cells;
    for (const auto& row : rows)
        for (uint32_t f = 0; f < fields; ++f) {
            uint32_t v = 0;
            if (f < row.size()) {
                if (auto* i = std::get_if<int64_t>(&row[f])) v = static_cast<uint32_t>(*i);
                else {
                    const auto& s = std::get<std::string>(row[f]);
                    v = static_cast<uint32_t>(strings.size());
                    strings.insert(strings.end(), s.begin(), s.end());
                    strings.push_back(0);
                }
            }
            cells.push_back(v);
        }
    std::vector<uint8_t> bytes = {'W', 'D', 'B', 'C'};
    auto put = [&](uint32_t v) { for (int i = 0; i < 4; ++i) bytes.push_back(uint8_t(v >> (8 * i))); };
    put(static_cast<uint32_t>(rows.size())); put(fields); put(fields * 4); put(static_cast<uint32_t>(strings.size()));
    for (uint32_t c : cells) put(c);
    bytes.insert(bytes.end(), strings.begin(), strings.end());
    auto dbc = std::make_unique<DBCFile>();
    return dbc->load(bytes) ? std::move(dbc) : nullptr;
}
std::unique_ptr<DBCFile> loadFile(const std::string& dir, const char* name) {
    std::ifstream in(dir + "/" + name, std::ios::binary);
    if (!in) return nullptr;
    std::vector<uint8_t> bytes((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    auto dbc = std::make_unique<DBCFile>();
    return dbc->load(bytes) ? std::move(dbc) : nullptr;
}

// AzerothCore HandleGMSurveySubmit, as a reader of the body.
struct Parsed { uint32_t main = 0; std::vector<std::tuple<uint32_t, uint8_t, std::string>> subs; std::string comment; bool ok = false; };
Parsed parse(const std::vector<uint8_t>& b) {
    Parsed p;
    size_t pos = 0;
    auto u32 = [&](uint32_t& v) { if (pos + 4 > b.size()) return false; std::memcpy(&v, &b[pos], 4); pos += 4; return true; };
    auto str = [&](std::string& s) {
        size_t end = pos;
        while (end < b.size() && b[end]) ++end;
        if (end >= b.size()) return false;
        s.assign(reinterpret_cast<const char*>(&b[pos]), end - pos);
        pos = end + 1;
        return true;
    };
    if (!u32(p.main)) return p;
    for (int i = 0; i < 10; ++i) {
        uint32_t id = 0;
        if (!u32(id)) return p;
        if (!id) break;
        if (pos >= b.size()) return p;
        const uint8_t rank = b[pos++];
        std::string c;
        if (!str(c)) return p;
        p.subs.emplace_back(id, rank, c);
    }
    if (!str(p.comment)) return p;
    p.ok = pos == b.size();
    return p;
}

void synthetic() {
    auto current = makeDbc(2, {{int64_t(0), int64_t(9)}, {int64_t(3), int64_t(6)}});
    std::vector<Field> s9 = {int64_t(9), int64_t(36), int64_t(37), int64_t(0)};
    s9.resize(11, int64_t(0));
    std::vector<Field> s6 = {int64_t(6), int64_t(28)};
    s6.resize(11, int64_t(0));
    auto surveys = makeDbc(11, {s6, s9});
    auto questions = makeDbc(18, {{int64_t(36), std::string("Was your problem solved?")},
                                  {int64_t(37), std::string("Overall experience:")},
                                  {int64_t(28), std::string("Old question")}});
    auto answers = makeDbc(20, {{int64_t(103), int64_t(2), int64_t(36), std::string("No")},
                                {int64_t(101), int64_t(0), int64_t(36), std::string("N/A")},
                                {int64_t(102), int64_t(1), int64_t(36), std::string("Yes")},
                                {int64_t(115), int64_t(1), int64_t(37), std::string("Much worse")}});
    GmSurvey s;
    s.load(current.get(), surveys.get(), questions.get(), answers.get(), 0);
    check(s.loaded() && s.surveyId() == 9, "GMSurveyCurrentSurvey picks the survey of the language");
    check(s.questionCount() == 2, "GMSurveySurveys lists the questions up to the first zero");
    check(s.question(1) && s.question(1)->text == "Was your problem solved?", "GMSurveyQuestion(1)");
    check(!s.question(0) && !s.question(3), "out-of-range questions answer nil");
    check(s.numAnswers(1) == 3 && s.numAnswers(2) == 1, "GMSurveyNumAnswers");
    check(s.answer(1, 1) && s.answer(1, 1)->text == "N/A" && s.answer(1, 3)->text == "No", "answers in Sort_Index order");
    check(!s.answer(1, 4), "past the last answer: nil");
    GmSurvey other;
    other.load(current.get(), surveys.get(), questions.get(), answers.get(), 3);
    check(other.surveyId() == 6 && other.questionCount() == 1, "another language row picks its survey");

    s.answerSubmit(1, 1, "thanks");
    s.answerSubmit(2, 5, "");
    s.commentSubmit("all good");
    Parsed p = parse(s.buildSubmit());
    check(p.ok && p.main == 9, "the body parses to its end as AzerothCore reads it");
    check(p.subs.size() == 2 && std::get<0>(p.subs[0]) == 36 && std::get<1>(p.subs[0]) == 1 &&
          std::get<2>(p.subs[0]) == "thanks" && std::get<0>(p.subs[1]) == 37 && std::get<1>(p.subs[1]) == 5,
          "each answered question: id, rank, comment");
    check(p.comment == "all good", "the closing comment after the zero id");
    check(!s.answerSubmit(7, 1, ""), "an unknown question is not recorded");
    s.clearAnswers();
    p = parse(s.buildSubmit());
    check(p.ok && p.subs.empty() && p.comment.empty(), "after clearing: the survey id, a zero and an empty comment");
}

void client(const std::string& dir) {
    auto current = loadFile(dir, "GMSurveyCurrentSurvey.dbc");
    auto surveys = loadFile(dir, "GMSurveySurveys.dbc");
    auto questions = loadFile(dir, "GMSurveyQuestions.dbc");
    auto answers = loadFile(dir, "GMSurveyAnswers.dbc");
    if (!current || !surveys || !questions || !answers) { std::printf("SKIP no client DBCs in %s\n", dir.c_str()); return; }
    GmSurvey s;
    s.load(current.get(), surveys.get(), questions.get(), answers.get());
    check(s.surveyId() == 9 && s.questionCount() == 7, "client: survey 9 with seven questions");
    check(s.numAnswers(1) == 12 && s.numAnswers(2) == 3, "client: the 0-10 scale and Yes/No");
    check(s.answer(2, 2) && s.answer(2, 2)->text == "Yes", "client: the second answer of question two is Yes");
    for (int i = 1; i <= 7; ++i) s.answerSubmit(i, 1, "");
    const Parsed p = parse(s.buildSubmit());
    check(p.ok && p.subs.size() == 7, "client: seven answers round-trip");
}
} // namespace

int main(int argc, char** argv) {
    synthetic();
    const char* env = std::getenv("WOWPS_DBC_DIR");
    client(argc > 1 ? argv[1] : env ? env : "Data/dbc");
    std::printf("%s (%d failures)\n", failures ? "FAILED" : "OK", failures);
    return failures ? 1 : 0;
}
