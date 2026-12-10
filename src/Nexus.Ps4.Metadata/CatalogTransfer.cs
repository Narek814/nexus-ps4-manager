using Nexus.Ps4.Core.Abstractions;
using Nexus.Ps4.Core.Models;
using Nexus.Ps4.Metadata.Json;

namespace Nexus.Ps4.Metadata;

public sealed record ImportResult(int Games, int Editions, int Facts, IReadOnlyList<string> Errors);

/// <summary>Импорт и экспорт каталога в JSON. Игра сопоставляется по CUSA любого её издания, затем по точному названию.</summary>
public sealed class CatalogTransfer(IGameRepository repo)
{
    public async Task<ImportResult> ImportAsync(CatalogDocument doc, string fallbackSource, CancellationToken ct = default)
    {
        int games = 0, editions = 0, facts = 0;
        var errors = new List<string>();
        var docSource = string.IsNullOrWhiteSpace(doc.Source) ? fallbackSource : doc.Source!;
        foreach (var g in doc.Games)
        {
            if (string.IsNullOrWhiteSpace(g.Title)) { errors.Add("Игра без названия пропущена"); continue; }
            var cusas = new List<(EditionDto Dto, CusaId Id)>();
            foreach (var e in g.Editions)
                if (CusaId.TryParse(e.Cusa, out var id)) cusas.Add((e, id));
                else errors.Add($"{g.Title}: некорректный CUSA '{e.Cusa}'");

            long? existingId = null;
            foreach (var (_, id) in cusas)
                if (await repo.FindEditionAsync(id, ct) is { } found) { existingId = found.GameId; break; }
            var existing = existingId is { } eid ? await repo.GetGameAsync(eid, ct) : null;

            var gameId = await repo.UpsertGameAsync(new Game
            {
                Id = existing?.Id ?? 0,
                Title = g.Title.Trim(),
                Description = g.Description ?? existing?.Description,
                Genre = g.Genre ?? existing?.Genre,
                ReleaseYear = g.ReleaseYear ?? existing?.ReleaseYear,
                CoverPath = existing?.CoverPath ?? g.CoverUrl,
            }, ct);
            games++;

            foreach (var (dto, id) in cusas)
            {
                var edId = await repo.UpsertEditionAsync(new Edition
                { GameId = gameId, Cusa = id, Region = dto.Region, ContentId = dto.ContentId, SizeBytes = dto.SizeBytes, Source = docSource }, ct);
                editions++;
                foreach (var l in dto.Languages)
                {
                    if (string.IsNullOrWhiteSpace(l.Language)) { errors.Add($"{id}: язык без кода пропущен"); continue; }
                    await repo.AddLanguageFactAsync(edId, new LanguageFact
                    {
                        Language = l.Language.Trim(), Aspect = l.Aspect, Present = l.Present, Trust = l.Trust,
                        SourceId = l.Source ?? docSource, ObservedAt = l.ObservedAt ?? DateTimeOffset.UtcNow, Note = l.Note,
                    }, ct);
                    facts++;
                }
            }
        }
        return new ImportResult(games, editions, facts, errors);
    }

    public async Task<CatalogDocument> ExportAsync(CancellationToken ct = default)
    {
        var doc = new CatalogDocument { Source = "export" };
        const int page = 500;
        for (var offset = 0; ; offset += page)
        {
            var batch = await repo.SearchAsync(new GameQuery { Limit = page, Offset = offset }, ct);
            foreach (var g in batch)
                doc.Games.Add(new GameDto
                {
                    Title = g.Title, Description = g.Description, Genre = g.Genre, ReleaseYear = g.ReleaseYear,
                    CoverUrl = g.CoverPath is { } p && Uri.TryCreate(p, UriKind.Absolute, out var u) && u.Scheme.StartsWith("http") ? p : null,
                    Editions = g.Editions.Select(e => new EditionDto
                    {
                        Cusa = e.Cusa.Value, Region = e.Region, ContentId = e.ContentId, SizeBytes = e.SizeBytes,
                        Languages = e.Languages.Select(l => new LanguageDto
                        { Language = l.Language, Aspect = l.Aspect, Present = l.Present, Trust = l.Trust, Source = l.SourceId, ObservedAt = l.ObservedAt, Note = l.Note }).ToList(),
                    }).ToList(),
                });
            if (batch.Count < page) break;
        }
        return doc;
    }
}
