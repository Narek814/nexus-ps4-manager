namespace Nexus.Ps4.Core.Models;

/// <summary>Игра как произведение. Языки хранятся НЕ здесь, а у конкретного издания (CUSA).</summary>
public sealed record Game
{
    public long Id { get; init; }
    public required string Title { get; init; }
    public string? Description { get; init; }
    public string? Genre { get; init; }
    public int? ReleaseYear { get; init; }
    public string? CoverPath { get; init; }
    public IReadOnlyList<Edition> Editions { get; init; } = [];
}

/// <summary>Конкретное издание игры с собственным CUSA ID.</summary>
public sealed record Edition
{
    public long Id { get; init; }
    public long GameId { get; init; }
    public required CusaId Cusa { get; init; }
    public Region Region { get; init; } = Region.Unknown;
    public string Platform { get; init; } = "PS4";
    public string? ContentId { get; init; }
    public long? SizeBytes { get; init; }
    public string? Source { get; init; }
    public IReadOnlyList<LanguageFact> Languages { get; init; } = [];
}

public enum Region { Unknown, Europe, America, Asia, Japan, Russia }
