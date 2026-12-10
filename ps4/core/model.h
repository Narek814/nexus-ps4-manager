#pragma once
// Модель каталога — зеркало C#-модели Windows-редактора (Nexus.Ps4.Core) и того же JSON-формата.
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace nexus {

// CUSA + 5 цифр. Normalize приводит " cusa-00419 " → "CUSA00419"; пустая строка — некорректный ID.
std::string NormalizeCusa(const std::string& input);
inline bool IsValidCusa(const std::string& input) { return !NormalizeCusa(input).empty(); }

enum class Region { Unknown, Europe, America, Asia, Japan, Russia };
enum class LanguageAspect { Voice, Subtitles, Interface };
enum class VerificationStatus { Unconfirmed = 0, Confirmed = 1, Absent = 2 };
enum class SourceTrust { Hint = 0, Community = 1, Official = 2, UserVerified = 3 };

struct LanguageFact {
    std::string language;  // "ru", "en"... в нижнем регистре
    LanguageAspect aspect = LanguageAspect::Voice;
    bool present = false;
    std::string source;
    SourceTrust trust = SourceTrust::Hint;
    std::string observedAt;  // ISO-8601; сравнивается как строка
    std::string note;
};

// Ссылка на собственный/законно полученный файл (задаётся пользователем в JSON каталога).
struct DownloadLink {
    std::string url;
    std::string label;
    std::string sha256;          // если задан — файл проверяется после загрузки
    std::optional<int64_t> sizeBytes;
};

struct Edition {
    std::string cusa;
    Region region = Region::Unknown;
    std::string contentId;
    std::optional<int64_t> sizeBytes;
    std::string source;
    std::vector<LanguageFact> languages;
    std::vector<DownloadLink> downloads;
};

struct Game {
    std::string title;
    std::string description;
    std::string genre;
    std::optional<int> releaseYear;
    std::string coverUrl;
    std::vector<Edition> editions;
};

// Строковые формы для JSON (camelCase, как у C#-редактора).
const char* ToString(Region r);
const char* ToString(LanguageAspect a);
const char* ToString(SourceTrust t);
Region ParseRegion(const std::string& s);
std::optional<LanguageAspect> ParseAspect(const std::string& s);
SourceTrust ParseTrust(const std::string& s);

// Русские подписи для интерфейса.
const char* RuLabel(VerificationStatus s);
const char* RuLabel(Region r);
const char* RuLabel(LanguageAspect a);
std::string RuLanguageName(const std::string& code);

}  // namespace nexus
