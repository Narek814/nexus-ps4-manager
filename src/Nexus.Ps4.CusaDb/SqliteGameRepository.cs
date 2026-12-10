using System.Globalization;
using System.Text;
using Dapper;
using Microsoft.Data.Sqlite;
using Nexus.Ps4.Core.Abstractions;
using Nexus.Ps4.Core.Models;
using Nexus.Ps4.Localization;

namespace Nexus.Ps4.CusaDb;

public sealed class SqliteGameRepository : IGameRepository
{
    public const int SchemaVersion = 1;
    private readonly string _cs;

    public SqliteGameRepository(string connectionString)
    {
        _cs = connectionString;
        using var c = Open();
        using var s = typeof(SqliteGameRepository).Assembly.GetManifestResourceStream("Nexus.Ps4.CusaDb.Schema.sql")!;
        c.Execute(new StreamReader(s).ReadToEnd());
        if (c.ExecuteScalar<long?>("SELECT version FROM schema_version") is null)
            c.Execute("INSERT INTO schema_version(version) VALUES (@SchemaVersion)", new { SchemaVersion });
    }

    public static SqliteGameRepository OpenFile(string path) =>
        new(new SqliteConnectionStringBuilder { DataSource = path, Mode = SqliteOpenMode.ReadWriteCreate }.ToString());

    private SqliteConnection Open()
    {
        var c = new SqliteConnection(_cs);
        c.Open();
        c.Execute("PRAGMA foreign_keys = ON;");
        return c;
    }

    public async Task<long> UpsertGameAsync(Game g, CancellationToken ct = default)
    {
        await using var c = Open();
        if (g.Id > 0)
        {
            await c.ExecuteAsync(new CommandDefinition(
                "UPDATE games SET title=@Title, description=@Description, genre=@Genre, release_year=@ReleaseYear, cover_path=@CoverPath WHERE id=@Id", g, cancellationToken: ct));
            return g.Id;
        }
        return await c.ExecuteScalarAsync<long>(new CommandDefinition(
            "INSERT INTO games(title,description,genre,release_year,cover_path) VALUES (@Title,@Description,@Genre,@ReleaseYear,@CoverPath) RETURNING id", g, cancellationToken: ct));
    }

    public async Task<long> UpsertEditionAsync(Edition e, CancellationToken ct = default)
    {
        await using var c = Open();
        return await c.ExecuteScalarAsync<long>(new CommandDefinition(@"
INSERT INTO editions(game_id,cusa,region,platform,content_id,size_bytes,source)
VALUES (@GameId,@Cusa,@Region,@Platform,@ContentId,@SizeBytes,@Source)
ON CONFLICT(cusa) DO UPDATE SET game_id=excluded.game_id, region=excluded.region, platform=excluded.platform,
  content_id=COALESCE(excluded.content_id, content_id), size_bytes=COALESCE(excluded.size_bytes, size_bytes), source=excluded.source
RETURNING id",
            new { e.GameId, Cusa = e.Cusa.Value, Region = (int)e.Region, e.Platform, e.ContentId, e.SizeBytes, e.Source }, cancellationToken: ct));
    }

    public async Task AddLanguageFactAsync(long editionId, LanguageFact f, CancellationToken ct = default)
    {
        await using var c = Open();
        await using var tx = c.BeginTransaction();
        var lang = f.Language.ToLowerInvariant();
        await c.ExecuteAsync(new CommandDefinition(@"
INSERT INTO language_facts(edition_id,language,aspect,present,source_id,trust,observed_at,note)
VALUES (@editionId,@lang,@Aspect,@Present,@SourceId,@Trust,@At,@Note)
ON CONFLICT(edition_id,language,aspect,source_id) DO UPDATE SET present=excluded.present, trust=excluded.trust, observed_at=excluded.observed_at, note=excluded.note",
            new { editionId, lang, Aspect = (int)f.Aspect, f.Present, f.SourceId, Trust = (int)f.Trust, At = f.ObservedAt.ToString("O"), f.Note }, tx, cancellationToken: ct));
        var facts = (await LoadFactsAsync(c, tx, editionId)).Where(x => x.Language == lang && x.Aspect == f.Aspect);
        var status = LocalizationResolver.Resolve(facts);
        await c.ExecuteAsync(new CommandDefinition(
            "INSERT OR REPLACE INTO language_status(edition_id,language,aspect,status) VALUES (@editionId,@lang,@a,@s)",
            new { editionId, lang, a = (int)f.Aspect, s = (int)status }, tx, cancellationToken: ct));
        tx.Commit();
    }

    public async Task<Edition?> FindEditionAsync(CusaId cusa, CancellationToken ct = default)
    {
        await using var c = Open();
        var row = await c.QuerySingleOrDefaultAsync<EditionRow>(new CommandDefinition(
            "SELECT id, game_id AS GameId, cusa, region, platform, content_id AS ContentId, size_bytes AS SizeBytes, source FROM editions WHERE cusa=@v", new { v = cusa.Value }, cancellationToken: ct));
        return row is null ? null : await ToEditionAsync(c, row);
    }

    public async Task<Game?> GetGameAsync(long id, CancellationToken ct = default)
    {
        await using var c = Open();
        var g = await c.QuerySingleOrDefaultAsync<GameRow>(new CommandDefinition(
            "SELECT id, title, description, genre, release_year AS ReleaseYear, cover_path AS CoverPath FROM games WHERE id=@id", new { id }, cancellationToken: ct));
        return g is null ? null : await ToGameAsync(c, g);
    }

    public async Task<IReadOnlyList<Game>> SearchAsync(GameQuery q, CancellationToken ct = default)
    {
        await using var c = Open();
        var sql = new StringBuilder("SELECT g.id, g.title, g.description, g.genre, g.release_year AS ReleaseYear, g.cover_path AS CoverPath FROM games g WHERE 1=1");
        var p = new DynamicParameters();
        var text = q.Text?.Trim();
        if (!string.IsNullOrEmpty(text))
        {
            if (CusaId.TryParse(text, out var cusa))
            {
                sql.Append(" AND EXISTS (SELECT 1 FROM editions e WHERE e.game_id=g.id AND e.cusa=@cusa)");
                p.Add("cusa", cusa.Value);
            }
            else if (text.StartsWith("CUSA", StringComparison.OrdinalIgnoreCase))
            {
                sql.Append(" AND EXISTS (SELECT 1 FROM editions e WHERE e.game_id=g.id AND e.cusa LIKE @cusaPrefix)");
                p.Add("cusaPrefix", text.ToUpperInvariant() + "%");
            }
            else
            {
                sql.Append(" AND g.id IN (SELECT rowid FROM games_fts WHERE games_fts MATCH @fts)");
                p.Add("fts", ToFtsQuery(text));
            }
        }
        if (!string.IsNullOrEmpty(q.Genre)) { sql.Append(" AND g.genre = @genre COLLATE NOCASE"); p.Add("genre", q.Genre); }
        if (q.Region is { } r) { sql.Append(" AND EXISTS (SELECT 1 FROM editions e WHERE e.game_id=g.id AND e.region=@region)"); p.Add("region", (int)r); }
        if (q.RussianVoiceOnly) AppendRu(sql, LanguageAspect.Voice);
        if (q.RussianSubtitlesOnly) AppendRu(sql, LanguageAspect.Subtitles);
        sql.Append(q.Sort switch
        {
            GameSort.ReleaseYearDesc => " ORDER BY g.release_year IS NULL, g.release_year DESC, g.title",
            GameSort.ReleaseYearAsc => " ORDER BY g.release_year IS NULL, g.release_year ASC, g.title",
            _ => " ORDER BY g.title COLLATE NOCASE",
        });
        sql.Append(" LIMIT @limit OFFSET @offset");
        p.Add("limit", q.Limit); p.Add("offset", q.Offset);

        var rows = await c.QueryAsync<GameRow>(new CommandDefinition(sql.ToString(), p, cancellationToken: ct));
        var result = new List<Game>();
        foreach (var row in rows) result.Add(await ToGameAsync(c, row));
        return result;
    }

    private static void AppendRu(StringBuilder sql, LanguageAspect a) =>
        sql.Append($" AND EXISTS (SELECT 1 FROM editions e JOIN language_status s ON s.edition_id=e.id WHERE e.game_id=g.id AND s.language='ru' AND s.aspect={(int)a} AND s.status={(int)VerificationStatus.Confirmed})");

    /// <summary>Каждое слово — префиксный поиск; кавычки экранируются, чтобы ввод пользователя не ломал синтаксис FTS.</summary>
    internal static string ToFtsQuery(string text) =>
        string.Join(' ', text.Split(' ', StringSplitOptions.RemoveEmptyEntries).Select(w => "\"" + w.Replace("\"", "\"\"") + "\"*"));

    private async Task<Game> ToGameAsync(SqliteConnection c, GameRow g)
    {
        var eds = await c.QueryAsync<EditionRow>(
            "SELECT id, game_id AS GameId, cusa, region, platform, content_id AS ContentId, size_bytes AS SizeBytes, source FROM editions WHERE game_id=@id ORDER BY cusa", new { id = g.Id });
        var list = new List<Edition>();
        foreach (var e in eds) list.Add(await ToEditionAsync(c, e));
        return new Game { Id = g.Id, Title = g.Title, Description = g.Description, Genre = g.Genre, ReleaseYear = g.ReleaseYear, CoverPath = g.CoverPath, Editions = list };
    }

    private static async Task<Edition> ToEditionAsync(SqliteConnection c, EditionRow e) => new()
    {
        Id = e.Id, GameId = e.GameId, Cusa = CusaId.Parse(e.Cusa), Region = (Region)e.Region, Platform = e.Platform,
        ContentId = e.ContentId, SizeBytes = e.SizeBytes, Source = e.Source, Languages = await LoadFactsAsync(c, null, e.Id),
    };

    private static async Task<IReadOnlyList<LanguageFact>> LoadFactsAsync(SqliteConnection c, SqliteTransaction? tx, long editionId) =>
        (await c.QueryAsync<FactRow>("SELECT language, aspect, present, source_id AS SourceId, trust, observed_at AS ObservedAt, note FROM language_facts WHERE edition_id=@editionId", new { editionId }, tx))
        .Select(r => new LanguageFact
        {
            Language = r.Language, Aspect = (LanguageAspect)r.Aspect, Present = r.Present != 0, SourceId = r.SourceId,
            Trust = (SourceTrust)r.Trust, ObservedAt = DateTimeOffset.Parse(r.ObservedAt, CultureInfo.InvariantCulture), Note = r.Note,
        }).ToList();

    private sealed class GameRow { public long Id { get; set; } public string Title { get; set; } = ""; public string? Description { get; set; } public string? Genre { get; set; } public int? ReleaseYear { get; set; } public string? CoverPath { get; set; } }
    private sealed class EditionRow { public long Id { get; set; } public long GameId { get; set; } public string Cusa { get; set; } = ""; public long Region { get; set; } public string Platform { get; set; } = "PS4"; public string? ContentId { get; set; } public long? SizeBytes { get; set; } public string? Source { get; set; } }
    private sealed class FactRow { public string Language { get; set; } = ""; public long Aspect { get; set; } public long Present { get; set; } public string SourceId { get; set; } = ""; public long Trust { get; set; } public string ObservedAt { get; set; } = ""; public string? Note { get; set; } }
}
