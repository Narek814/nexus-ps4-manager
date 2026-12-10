using Nexus.Ps4.Core.Models;
using Nexus.Ps4.Localization;
namespace Nexus.Ps4.Catalog.ViewModels;

/// <summary>Строка таблицы языков в карточке издания.</summary>
public sealed record LanguageRow(string Language, string Aspect, VerificationStatus Status, string StatusText, string Sources);

/// <summary>Издание (CUSA) с итоговыми статусами языков.</summary>
public sealed class EditionViewModel
{
    public EditionViewModel(Edition e)
    {
        Model = e;
        Cusa = e.Cusa.Value;
        Region = LanguageNames.Of(e.Region);
        Size = LanguageNames.Size(e.SizeBytes);
        Source = e.Source ?? "—";
        RuVoice = LocalizationResolver.StatusOf(e.Languages, "ru", LanguageAspect.Voice);
        RuSubtitles = LocalizationResolver.StatusOf(e.Languages, "ru", LanguageAspect.Subtitles);
        RuInterface = LocalizationResolver.StatusOf(e.Languages, "ru", LanguageAspect.Interface);
        EnVoice = LocalizationResolver.StatusOf(e.Languages, "en", LanguageAspect.Voice);
        var verdicts = LocalizationResolver.Summarize(e.Languages);
        Languages = verdicts.Select(v => new LanguageRow(LanguageNames.Of(v.Language), LanguageNames.Of(v.Aspect), v.Status,
            LanguageNames.Of(v.Status), string.Join(", ", v.Sources))).ToList();
        OtherLanguages = string.Join(", ", verdicts.Where(v => v.Language is not ("ru" or "en") && v.Status == VerificationStatus.Confirmed)
            .Select(v => LanguageNames.Of(v.Language)).Distinct());
        if (OtherLanguages.Length == 0) OtherLanguages = "нет подтверждённых";
    }
    public Edition Model { get; }
    public string Cusa { get; }
    public string Region { get; }
    public string Size { get; }
    public string Source { get; }
    public VerificationStatus RuVoice { get; }
    public VerificationStatus RuSubtitles { get; }
    public VerificationStatus RuInterface { get; }
    public VerificationStatus EnVoice { get; }
    public string OtherLanguages { get; }
    public IReadOnlyList<LanguageRow> Languages { get; }
}

public sealed class GameCardViewModel
{
    public GameCardViewModel(Game g)
    {
        Model = g;
        Editions = g.Editions.Select(e => new EditionViewModel(e)).ToList();
        Initials = string.Concat(g.Title.Split(' ', StringSplitOptions.RemoveEmptyEntries).Take(2).Select(w => char.ToUpperInvariant(w[0])));
        CusaList = Editions.Count == 0 ? "—" : string.Join(", ", Editions.Select(e => e.Cusa));
        // Лучший статус среди изданий: показываем «Подтверждено», если хотя бы одно издание подтверждено.
        RuVoice = Best(Editions.Select(e => e.RuVoice));
        RuSubtitles = Best(Editions.Select(e => e.RuSubtitles));
        AccentHue = Math.Abs(g.Title.GetHashCode(StringComparison.Ordinal)) % 360;
    }
    public Game Model { get; }
    public string Title => Model.Title;
    public string Description => Model.Description ?? "Описание отсутствует.";
    public string Genre => Model.Genre ?? "—";
    public string Year => Model.ReleaseYear?.ToString() ?? "—";
    public string? CoverPath => Model.CoverPath;
    public string Initials { get; }
    public string CusaList { get; }
    public int AccentHue { get; }
    public VerificationStatus RuVoice { get; }
    public VerificationStatus RuSubtitles { get; }
    public IReadOnlyList<EditionViewModel> Editions { get; }

    private static VerificationStatus Best(IEnumerable<VerificationStatus> s)
    {
        var list = s.ToList();
        if (list.Contains(VerificationStatus.Confirmed)) return VerificationStatus.Confirmed;
        if (list.Count > 0 && list.All(x => x == VerificationStatus.Absent)) return VerificationStatus.Absent;
        return VerificationStatus.Unconfirmed;
    }
}
