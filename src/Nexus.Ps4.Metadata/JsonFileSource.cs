using Nexus.Ps4.Core.Abstractions;
using Nexus.Ps4.Core.Models;
using Nexus.Ps4.Metadata.Json;

namespace Nexus.Ps4.Metadata;

/// <summary>Источник метаданных и языков из локального JSON-файла каталога (свой или из сообщества).</summary>
public sealed class JsonFileSource : IMetadataSource, ILocalizationSource
{
    private readonly string _path;
    private Dictionary<string, (GameDto Game, EditionDto Edition)>? _index;
    private readonly SemaphoreSlim _lock = new(1, 1);

    public JsonFileSource(string path, SourceTrust trust = SourceTrust.Community)
    {
        _path = path;
        Trust = trust;
        Id = "json:" + Path.GetFileNameWithoutExtension(path);
        DisplayName = "JSON: " + Path.GetFileName(path);
    }

    public string Id { get; }
    public string DisplayName { get; }
    public SourceTrust Trust { get; }

    public async Task<EditionMetadata?> GetAsync(CusaId cusa, CancellationToken ct)
    {
        var idx = await IndexAsync(ct);
        if (!idx.TryGetValue(cusa.Value, out var x)) return null;
        return new EditionMetadata(cusa, x.Game.Title, x.Game.Description, x.Game.Genre, x.Game.ReleaseYear, x.Edition.Region,
            x.Game.CoverUrl, x.Edition.SizeBytes, Id);
    }

    public async Task<IReadOnlyList<LanguageFact>> GetLanguagesAsync(CusaId cusa, CancellationToken ct)
    {
        var idx = await IndexAsync(ct);
        if (!idx.TryGetValue(cusa.Value, out var x)) return [];
        // Доверие файла — потолок: файл сообщества не может объявить себя «официальным».
        return x.Edition.Languages.Where(l => !string.IsNullOrWhiteSpace(l.Language)).Select(l => new LanguageFact
        {
            Language = l.Language, Aspect = l.Aspect, Present = l.Present, SourceId = Id,
            Trust = (SourceTrust)Math.Min((int)l.Trust, (int)Trust), ObservedAt = l.ObservedAt ?? File.GetLastWriteTimeUtc(_path), Note = l.Note,
        }).ToList();
    }

    private async Task<Dictionary<string, (GameDto Game, EditionDto Edition)>> IndexAsync(CancellationToken ct)
    {
        if (_index is not null) return _index;
        await _lock.WaitAsync(ct);
        try
        {
            if (_index is not null) return _index;
            await using var s = File.OpenRead(_path);
            var doc = await CatalogDocument.LoadAsync(s, ct);
            var idx = new Dictionary<string, (GameDto Game, EditionDto Edition)>();
            foreach (var g in doc.Games)
                foreach (var e in g.Editions)
                    if (CusaId.TryParse(e.Cusa, out var id)) idx[id.Value] = (g, e);
            return _index = idx;
        }
        finally { _lock.Release(); }
    }
}
