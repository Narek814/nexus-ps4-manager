using Nexus.Ps4.Core.Abstractions;
using Nexus.Ps4.Core.Models;

namespace Nexus.Ps4.Metadata;

public sealed record RefreshResult(bool Found, int Facts, IReadOnlyList<string> Errors);

/// <summary>
/// Обновляет издание из всех включённых источников. Поля метаданных: первое непустое значение по порядку источников;
/// уже заполненные поля не затираются. Языки: каждый источник добавляет свои факты, итог считает LocalizationResolver.
/// </summary>
public sealed class MetadataService(IGameRepository repo, SourceRegistry registry, CoverCache? covers = null)
{
    public async Task<RefreshResult> RefreshAsync(CusaId cusa, CancellationToken ct = default)
    {
        var errors = new List<string>();
        var metas = new List<EditionMetadata>();
        foreach (var s in registry.Metadata)
        {
            try { if (await s.GetAsync(cusa, ct) is { } m) metas.Add(m); }
            catch (Exception ex) when (ex is not OperationCanceledException) { errors.Add($"{s.DisplayName}: {ex.Message}"); }
        }
        var facts = new List<LanguageFact>();
        foreach (var s in registry.Localization)
        {
            try { facts.AddRange(await s.GetLanguagesAsync(cusa, ct)); }
            catch (Exception ex) when (ex is not OperationCanceledException) { errors.Add($"{s.DisplayName}: {ex.Message}"); }
        }

        var edition = await repo.FindEditionAsync(cusa, ct);
        if (edition is null && metas.Count == 0 && facts.Count == 0) return new RefreshResult(false, 0, errors);

        T? First<T>(Func<EditionMetadata, T?> f) => metas.Select(f).FirstOrDefault(v => v is not null);
        var game = edition is null ? null : await repo.GetGameAsync(edition.GameId, ct);
        string? cover = game?.CoverPath;
        if (cover is null || !File.Exists(cover))
        {
            var url = First(m => m.CoverUrl);
            if (covers is not null && url is not null)
                try { cover = await covers.GetAsync(url, ct) ?? cover ?? url; }
                catch (HttpRequestException ex) { errors.Add($"Обложка: {ex.Message}"); cover ??= url; }
            else cover ??= url;
        }

        var gameId = await repo.UpsertGameAsync(new Game
        {
            Id = game?.Id ?? 0,
            Title = game?.Title ?? First(m => m.Title) ?? cusa.Value,
            Description = game?.Description ?? First(m => m.Description),
            Genre = game?.Genre ?? First(m => m.Genre),
            ReleaseYear = game?.ReleaseYear ?? metas.Select(m => m.ReleaseYear).FirstOrDefault(y => y is not null),
            CoverPath = cover,
        }, ct);
        var edId = await repo.UpsertEditionAsync(new Edition
        {
            GameId = gameId, Cusa = cusa,
            Region = edition is { Region: not Region.Unknown } ? edition.Region : metas.Select(m => m.Region).FirstOrDefault(r => r is not null and not Region.Unknown) ?? Region.Unknown,
            ContentId = edition?.ContentId,
            SizeBytes = edition?.SizeBytes ?? metas.Select(m => m.SizeBytes).FirstOrDefault(v => v is not null),
            Source = edition?.Source ?? metas.FirstOrDefault()?.SourceId,
        }, ct);
        foreach (var f in facts) await repo.AddLanguageFactAsync(edId, f, ct);
        return new RefreshResult(true, facts.Count, errors);
    }
}
