#pragma once

// The GM survey (Blizzard_GMSurveyUI).
//
// AzerothCore WorldSession::HandleGMResponseResolve answers CMSG_GMRESPONSE_RESOLVE with
// SMSG_GMRESPONSE_STATUS_UPDATE uint8(getSurvey): 1 asks the client to offer the survey
// (the GMSURVEY_DISPLAY event; 0 is UPDATE_TICKET). The survey is the client's own tables:
//
//   GMSurveyCurrentSurvey  0 LANGID, 1 GMSURVEY_ID
//   GMSurveySurveys        0 ID, 1..10 the question ids
//   GMSurveyQuestions      0 ID, 1.. Question (localized string)
//   GMSurveyAnswers        0 ID, 1 Sort_Index, 2 GMSurveyQuestionID, 3.. Answer (localized string)
//
// The answers go back in CMSG_GMSURVEY_SUBMIT, read by AzerothCore HandleGMSurveySubmit as
// uint32 mainSurvey, then up to ten (uint32 subSurveyId, uint8 rank, string comment) ended by a
// zero id, then the closing string comment.
//
// The Lua side (GMSurveyQuestion / GMSurveyNumAnswers / GMSurveyAnswer / GMSurveyAnswerSubmit /
// GMSurveyCommentSubmit / GMSurveySubmit) is in src/addons/lua_system_api.cpp. The argument
// conventions (1-based question and answer indexes, rank = the answer's Sort_Index) are this
// client's reading; the original GMSurveyFrame.lua is not in this repository to check against.

#include <cstdint>
#include <string>
#include <vector>

namespace wowee {
namespace pipeline { class DBCFile; }
namespace game {

class GmSurvey {
public:
    struct Answer { uint32_t id = 0, sortIndex = 0; std::string text; };
    struct Question { uint32_t id = 0; std::string text; std::vector<Answer> answers; };

    void load(const pipeline::DBCFile* currentSurvey, const pipeline::DBCFile* surveys,
              const pipeline::DBCFile* questions, const pipeline::DBCFile* answers, uint32_t langId = 0);

    [[nodiscard]] bool loaded() const { return surveyId_ != 0; }
    [[nodiscard]] uint32_t surveyId() const { return surveyId_; }
    [[nodiscard]] size_t questionCount() const { return questions_.size(); }

    /// 1-based. nullptr past the last question.
    [[nodiscard]] const Question* question(int index) const;
    [[nodiscard]] int numAnswers(int index) const;
    /// 1-based answer of a 1-based question, in Sort_Index order.
    [[nodiscard]] const Answer* answer(int index, int answerIndex) const;

    /// Records the answer to question `index` (rank, the chosen answer's Sort_Index) and its comment.
    bool answerSubmit(int index, uint8_t rank, const std::string& comment);
    void commentSubmit(const std::string& comment) { comment_ = comment; }

    /// The CMSG_GMSURVEY_SUBMIT body of the answers given so far.
    [[nodiscard]] std::vector<uint8_t> buildSubmit() const;
    /// Forget the answers (after a submit, or when the frame closes).
    void clearAnswers();

private:
    struct Given { bool set = false; uint8_t rank = 0; std::string comment; };
    uint32_t surveyId_ = 0;
    std::vector<Question> questions_;
    std::vector<Given> given_;
    std::string comment_;
};

} // namespace game
} // namespace wowee
