namespace Nexus.Ps4.Core.Models;

public enum LanguageAspect { Voice, Subtitles, Interface }

/// <summary>Подтверждено / Не подтверждено / Отсутствует.</summary>
public enum VerificationStatus { Unconfirmed = 0, Confirmed = 1, Absent = 2 }

/// <summary>Насколько надёжен источник факта. Влияет на итоговый статус.</summary>
public enum SourceTrust { Hint = 0, Community = 1, Official = 2, UserVerified = 3 }

/// <summary>Одно утверждение о языке издания от одного источника.</summary>
public sealed record LanguageFact
{
    /// <summary>Код языка BCP-47 без региона: "ru", "en", "de"...</summary>
    public required string Language { get; init; }
    public required LanguageAspect Aspect { get; init; }
    /// <summary>true — язык есть, false — источник утверждает, что его нет.</summary>
    public required bool Present { get; init; }
    public required string SourceId { get; init; }
    public SourceTrust Trust { get; init; }
    public DateTimeOffset ObservedAt { get; init; } = DateTimeOffset.UtcNow;
    public string? Note { get; init; }
}

/// <summary>Итоговый вывод по одному языку и аспекту.</summary>
public sealed record LanguageVerdict(string Language, LanguageAspect Aspect, VerificationStatus Status, IReadOnlyList<string> Sources);
