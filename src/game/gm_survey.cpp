#include "game/gm_survey.hpp"
#include "pipeline/dbc_loader.hpp"

#include <algorithm>
#include <unordered_map>

namespace wowee {
namespace game {

namespace {
bool usable(const pipeline::DBCFile* dbc, uint32_t minFields) {
    return dbc && dbc->isLoaded() && dbc->getFieldCount() >= minFields;
}
// A localized string column: the first non-empty locale from `first` (16 locales follow the id).
std::string localized(const pipeline::DBCFile* dbc, uint32_t row, uint32_t first) {
    const uint32_t last = std::min(dbc->getFieldCount(), first + 16);
    for (uint32_t f = first; f < last; ++f) {
        std::string s = dbc->getString(row, f);
        if (!s.empty()) return s;
    }
    return {};
}
void putU32(std::vector<uint8_t>& out, uint32_t v) {
    for (int i = 0; i < 4; ++i) out.push_back(static_cast<uint8_t>(v >> (8 * i)));
}
void putString(std::vector<uint8_t>& out, const std::string& s) {
    out.insert(out.end(), s.begin(), s.end());
    out.push_back(0);
}
} // namespace

void GmSurvey::load(const pipeline::DBCFile* current, const pipeline::DBCFile* surveys,
                    const pipeline::DBCFile* questions, const pipeline::DBCFile* answers, uint32_t langId) {
    surveyId_ = 0;
    questions_.clear();
    given_.clear();
    comment_.clear();
    if (!usable(current, 2) || !usable(surveys, 11) || !usable(questions, 2)) return;
    for (uint32_t r = 0; r < current->getRecordCount(); ++r) {
        if (current->getUInt32(r, 0) == langId || !surveyId_) surveyId_ = current->getUInt32(r, 1);
        if (current->getUInt32(r, 0) == langId) break;
    }
    const int32_t s = surveys->findRecordById(surveyId_);
    if (s < 0) { surveyId_ = 0; return; }
    std::unordered_map<uint32_t, std::vector<Answer>> answersByQuestion;
    if (usable(answers, 4)) {
        for (uint32_t r = 0; r < answers->getRecordCount(); ++r) {
            Answer a{answers->getUInt32(r, 0), answers->getUInt32(r, 1), localized(answers, r, 3)};
            answersByQuestion[answers->getUInt32(r, 2)].push_back(std::move(a));
        }
    }
    for (uint32_t f = 1; f <= 10; ++f) {
        const uint32_t qid = surveys->getUInt32(static_cast<uint32_t>(s), f);
        if (!qid) break;
        const int32_t q = questions->findRecordById(qid);
        if (q < 0) continue;
        Question question{qid, localized(questions, static_cast<uint32_t>(q), 1), std::move(answersByQuestion[qid])};
        std::stable_sort(question.answers.begin(), question.answers.end(),
                         [](const Answer& a, const Answer& b) { return a.sortIndex < b.sortIndex; });
        questions_.push_back(std::move(question));
    }
    given_.assign(questions_.size(), {});
}

const GmSurvey::Question* GmSurvey::question(int index) const {
    if (index < 1 || static_cast<size_t>(index) > questions_.size()) return nullptr;
    return &questions_[static_cast<size_t>(index - 1)];
}

int GmSurvey::numAnswers(int index) const {
    const auto* q = question(index);
    return q ? static_cast<int>(q->answers.size()) : 0;
}

const GmSurvey::Answer* GmSurvey::answer(int index, int answerIndex) const {
    const auto* q = question(index);
    if (!q || answerIndex < 1 || static_cast<size_t>(answerIndex) > q->answers.size()) return nullptr;
    return &q->answers[static_cast<size_t>(answerIndex - 1)];
}

bool GmSurvey::answerSubmit(int index, uint8_t rank, const std::string& comment) {
    if (!question(index)) return false;
    auto& g = given_[static_cast<size_t>(index - 1)];
    g.set = true;
    g.rank = rank;
    g.comment = comment;
    return true;
}

std::vector<uint8_t> GmSurvey::buildSubmit() const {
    std::vector<uint8_t> out;
    putU32(out, surveyId_);
    for (size_t i = 0; i < questions_.size() && i < 10; ++i) {
        if (!given_[i].set) continue;
        putU32(out, questions_[i].id);
        out.push_back(given_[i].rank);
        putString(out, given_[i].comment);
    }
    // AzerothCore stops at a zero id; ten answered questions need no terminator.
    size_t answered = 0;
    for (const auto& g : given_) answered += g.set;
    if (answered < 10) putU32(out, 0);
    putString(out, comment_);
    return out;
}

void GmSurvey::clearAnswers() {
    given_.assign(questions_.size(), {});
    comment_.clear();
}

} // namespace game
} // namespace wowee
