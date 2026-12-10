using Nexus.Ps4.Core.Models;

namespace Nexus.Ps4.Core.Abstractions;

/// <summary>Расширяемый источник метаданных (описание, жанр, обложка...). Новые источники — новые реализации.</summary>
public interface IMetadataSource
{
    string Id { get; }
    string DisplayName { get; }
    Task<EditionMetadata?> GetAsync(CusaId cusa, CancellationToken ct);
}

/// <summary>Расширяемый источник данных о языках КОНКРЕТНОГО издания.</summary>
public interface ILocalizationSource
{
    string Id { get; }
    string DisplayName { get; }
    SourceTrust Trust { get; }
    Task<IReadOnlyList<LanguageFact>> GetLanguagesAsync(CusaId cusa, CancellationToken ct);
}

public sealed record EditionMetadata(
    CusaId Cusa, string? Title, string? Description, string? Genre, int? ReleaseYear,
    Region? Region, string? CoverUrl, long? SizeBytes, string SourceId);
