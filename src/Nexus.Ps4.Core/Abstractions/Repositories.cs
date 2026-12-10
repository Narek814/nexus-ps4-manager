using Nexus.Ps4.Core.Models;

namespace Nexus.Ps4.Core.Abstractions;

public interface IGameRepository
{
    Task<long> UpsertGameAsync(Game game, CancellationToken ct = default);
    Task<long> UpsertEditionAsync(Edition edition, CancellationToken ct = default);
    Task AddLanguageFactAsync(long editionId, LanguageFact fact, CancellationToken ct = default);
    Task<Game?> GetGameAsync(long id, CancellationToken ct = default);
    Task<Edition?> FindEditionAsync(CusaId cusa, CancellationToken ct = default);
    Task<IReadOnlyList<Game>> SearchAsync(GameQuery query, CancellationToken ct = default);
}

public enum GameSort { Title, ReleaseYearDesc, ReleaseYearAsc }

public sealed record GameQuery
{
    /// <summary>Текст: название или CUSA ID.</summary>
    public string? Text { get; init; }
    public string? Genre { get; init; }
    public Region? Region { get; init; }
    /// <summary>Только издания с ПОДТВЕРЖДЁННОЙ русской озвучкой.</summary>
    public bool RussianVoiceOnly { get; init; }
    public bool RussianSubtitlesOnly { get; init; }
    public GameSort Sort { get; init; } = GameSort.Title;
    public int Limit { get; init; } = 200;
    public int Offset { get; init; }
}
