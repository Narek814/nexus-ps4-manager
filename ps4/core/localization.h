#pragma once
// Правила подтверждения локализации — те же, что у LocalizationResolver в C#:
// 1. Hint (param.sfo, название, регион) никогда не даёт Confirmed/Absent.
// 2. Проверка пользователя главнее всего (берётся самая поздняя).
// 3. Иначе Official (если официальные источники согласны).
// 4. Иначе ≥2 разных источника сообщества без противоречий.
// 5. Противоречие → Unconfirmed.
#include <string>
#include <vector>

#include "model.h"

namespace nexus {

VerificationStatus Resolve(const std::vector<LanguageFact>& facts);
VerificationStatus StatusOf(const Edition& e, const std::string& lang, LanguageAspect aspect);

// Лучший статус среди изданий игры: Confirmed, если хотя бы одно подтверждено; Absent — только если все Absent.
VerificationStatus BestStatus(const Game& g, const std::string& lang, LanguageAspect aspect);

struct LanguageVerdict {
    std::string language;
    LanguageAspect aspect;
    VerificationStatus status;
    std::vector<std::string> sources;
};
std::vector<LanguageVerdict> Summarize(const Edition& e);

}  // namespace nexus
