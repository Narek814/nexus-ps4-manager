using System.Text.Json;
using System.Text.Json.Serialization;
using Nexus.Ps4.Core.Models;

namespace Nexus.Ps4.Metadata.Json;

/// <summary>
/// Формат файла каталога (импорт/экспорт и источник «JSON-файл»). Версионирован.
/// Языки задаются у издания; trust: hint | community | official | user.
/// </summary>
public sealed class CatalogDocument
{
    public int FormatVersion { get; set; } = 1;
    public string? Source { get; set; }
    public List<GameDto> Games { get; set; } = [];

    public static readonly JsonSerializerOptions Options = new()
    {
        PropertyNamingPolicy = JsonNamingPolicy.CamelCase,
        WriteIndented = true,
        DefaultIgnoreCondition = JsonIgnoreCondition.WhenWritingNull,
        Converters = { new JsonStringEnumConverter(JsonNamingPolicy.CamelCase) },
        Encoder = System.Text.Encodings.Web.JavaScriptEncoder.UnsafeRelaxedJsonEscaping,
    };

    public static async Task<CatalogDocument> LoadAsync(Stream s, CancellationToken ct = default)
    {
        var doc = await JsonSerializer.DeserializeAsync<CatalogDocument>(s, Options, ct) ?? throw new InvalidDataException("Пустой файл каталога");
        if (doc.FormatVersion != 1) throw new InvalidDataException($"Неподдерживаемая версия формата: {doc.FormatVersion}");
        return doc;
    }

    public Task SaveAsync(Stream s, CancellationToken ct = default) => JsonSerializer.SerializeAsync(s, this, Options, ct);
}

public sealed class GameDto
{
    public string Title { get; set; } = "";
    public string? Description { get; set; }
    public string? Genre { get; set; }
    public int? ReleaseYear { get; set; }
    public string? CoverUrl { get; set; }
    public List<EditionDto> Editions { get; set; } = [];
}

public sealed class EditionDto
{
    public string Cusa { get; set; } = "";
    public Region Region { get; set; }
    public string? ContentId { get; set; }
    public long? SizeBytes { get; set; }
    public List<LanguageDto> Languages { get; set; } = [];
}

public sealed class LanguageDto
{
    public string Language { get; set; } = "";
    public LanguageAspect Aspect { get; set; }
    public bool Present { get; set; }
    public SourceTrust Trust { get; set; }
    /// <summary>Если не задан — используется Source документа.</summary>
    public string? Source { get; set; }
    public DateTimeOffset? ObservedAt { get; set; }
    public string? Note { get; set; }
}
