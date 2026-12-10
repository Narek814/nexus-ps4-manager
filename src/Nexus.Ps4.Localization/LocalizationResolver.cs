using Nexus.Ps4.Core.Models;

namespace Nexus.Ps4.Localization;

/// <summary>
/// Сводит факты из разных источников в статус. Правила:
/// 1. Подсказки (Hint: param.sfo, название, регион) никогда не дают Confirmed/Absent.
/// 2. Проверка пользователя главнее всего.
/// 3. Иначе Official или ≥2 согласных Community → Confirmed (или Absent).
/// 4. Противоречие источников одного уровня → Unconfirmed.
/// </summary>
public static class LocalizationResolver
{
    public static VerificationStatus Resolve(IEnumerable<LanguageFact> facts)
    {
        var list = facts.Where(f => f.Trust > SourceTrust.Hint).ToList();
        if (list.Count == 0) return VerificationStatus.Unconfirmed;

        var user = list.Where(f => f.Trust == SourceTrust.UserVerified).OrderByDescending(f => f.ObservedAt).FirstOrDefault();
        if (user is not null) return ToStatus(user.Present);

        var official = list.Where(f => f.Trust == SourceTrust.Official).ToList();
        if (official.Count > 0)
            return official.All(f => f.Present == official[0].Present) ? ToStatus(official[0].Present) : VerificationStatus.Unconfirmed;

        var yes = list.Where(f => f.Present).Select(f => f.SourceId).Distinct().Count();
        var no = list.Where(f => !f.Present).Select(f => f.SourceId).Distinct().Count();
        if (yes >= 2 && no == 0) return VerificationStatus.Confirmed;
        if (no >= 2 && yes == 0) return VerificationStatus.Absent;
        return VerificationStatus.Unconfirmed;
    }

    public static IReadOnlyList<LanguageVerdict> Summarize(IEnumerable<LanguageFact> facts) =>
        facts.GroupBy(f => (Lang: f.Language.ToLowerInvariant(), f.Aspect))
             .Select(g => new LanguageVerdict(g.Key.Lang, g.Key.Aspect, Resolve(g),
                     g.Select(f => f.SourceId).Distinct().ToList()))
             .OrderBy(v => v.Language).ThenBy(v => v.Aspect).ToList();

    public static VerificationStatus StatusOf(IEnumerable<LanguageFact> facts, string lang, LanguageAspect aspect) =>
        Resolve(facts.Where(f => f.Aspect == aspect && string.Equals(f.Language, lang, StringComparison.OrdinalIgnoreCase)));

    private static VerificationStatus ToStatus(bool present) => present ? VerificationStatus.Confirmed : VerificationStatus.Absent;
}
