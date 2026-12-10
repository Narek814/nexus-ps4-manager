using Microsoft.Data.Sqlite;
using Nexus.Ps4.Core.Abstractions;
using Nexus.Ps4.Core.Models;
using Nexus.Ps4.CusaDb;
namespace Nexus.Ps4.Tests;

public sealed class SqliteGameRepositoryTests : IDisposable
{
    private readonly SqliteConnection _keepAlive;
    private readonly SqliteGameRepository _repo;

    public SqliteGameRepositoryTests()
    {
        var cs = $"Data Source=t{Guid.NewGuid():N};Mode=Memory;Cache=Shared";
        _keepAlive = new SqliteConnection(cs); _keepAlive.Open();
        _repo = new SqliteGameRepository(cs);
    }
    public void Dispose() => _keepAlive.Dispose();

    private async Task<long> Seed(string title, string cusa, int? year = null, string? genre = null, Region region = Region.Europe)
    {
        var g = await _repo.UpsertGameAsync(new Game { Title = title, ReleaseYear = year, Genre = genre });
        return await _repo.UpsertEditionAsync(new Edition { GameId = g, Cusa = CusaId.Parse(cusa), Region = region });
    }
    private static LanguageFact Ru(LanguageAspect a, bool present, SourceTrust t, string src) => new() { Language = "ru", Aspect = a, Present = present, SourceId = src, Trust = t };

    [Fact]
    public async Task Search_by_title_prefix_and_cyrillic()
    {
        await Seed("The Last of Us Remastered", "CUSA00552");
        await Seed("Одни из нас", "CUSA00556");
        Assert.Single(await _repo.SearchAsync(new GameQuery { Text = "last rem" }));
        Assert.Single(await _repo.SearchAsync(new GameQuery { Text = "одни" }));
        Assert.Empty(await _repo.SearchAsync(new GameQuery { Text = "zzz" }));
    }

    [Fact]
    public async Task Search_by_cusa_exact_and_prefix()
    {
        await Seed("A", "CUSA00552"); await Seed("B", "CUSA01234");
        Assert.Equal("A", Assert.Single(await _repo.SearchAsync(new GameQuery { Text = "cusa-00552" })).Title);
        Assert.Equal(2, (await _repo.SearchAsync(new GameQuery { Text = "CUSA0" })).Count);
    }

    [Fact]
    public async Task Hostile_text_does_not_break_fts() =>
        await _repo.SearchAsync(new GameQuery { Text = "\" OR * NEAR( -" });

    [Fact]
    public async Task Sort_and_filters()
    {
        await Seed("B", "CUSA00002", 2015, "RPG"); await Seed("A", "CUSA00001", 2020, "Action", Region.America); await Seed("C", "CUSA00003", null, "RPG");
        Assert.Equal(["A", "B", "C"], (await _repo.SearchAsync(new GameQuery())).Select(g => g.Title));
        Assert.Equal(["A", "B", "C"], (await _repo.SearchAsync(new GameQuery { Sort = GameSort.ReleaseYearDesc })).Select(g => g.Title));
        Assert.Equal(["B", "C"], (await _repo.SearchAsync(new GameQuery { Genre = "rpg" })).Select(g => g.Title));
        Assert.Equal(["A"], (await _repo.SearchAsync(new GameQuery { Region = Region.America })).Select(g => g.Title));
    }

    [Fact]
    public async Task Russian_voice_filter_only_shows_confirmed()
    {
        var confirmed = await Seed("Confirmed", "CUSA00001");
        var hinted = await Seed("OnlyHint", "CUSA00002");
        var absent = await Seed("Absent", "CUSA00003");
        await _repo.AddLanguageFactAsync(confirmed, Ru(LanguageAspect.Voice, true, SourceTrust.Official, "store"));
        await _repo.AddLanguageFactAsync(hinted, Ru(LanguageAspect.Voice, true, SourceTrust.Hint, "sfo"));
        await _repo.AddLanguageFactAsync(absent, Ru(LanguageAspect.Voice, false, SourceTrust.Official, "store"));
        await _repo.AddLanguageFactAsync(hinted, Ru(LanguageAspect.Subtitles, true, SourceTrust.UserVerified, "me"));

        Assert.Equal(["Confirmed"], (await _repo.SearchAsync(new GameQuery { RussianVoiceOnly = true })).Select(g => g.Title));
        Assert.Equal(["OnlyHint"], (await _repo.SearchAsync(new GameQuery { RussianSubtitlesOnly = true })).Select(g => g.Title));
    }

    [Fact]
    public async Task Language_is_per_edition_not_per_game()
    {
        var g = await _repo.UpsertGameAsync(new Game { Title = "Same Game" });
        var eu = await _repo.UpsertEditionAsync(new Edition { GameId = g, Cusa = CusaId.Parse("CUSA00010"), Region = Region.Europe });
        await _repo.UpsertEditionAsync(new Edition { GameId = g, Cusa = CusaId.Parse("CUSA00011"), Region = Region.America });
        await _repo.AddLanguageFactAsync(eu, Ru(LanguageAspect.Voice, true, SourceTrust.Official, "store"));

        var us = await _repo.FindEditionAsync(CusaId.Parse("CUSA00011"));
        Assert.NotNull(us); Assert.Empty(us!.Languages);
        var euEd = await _repo.FindEditionAsync(CusaId.Parse("CUSA00010"));
        Assert.Single(euEd!.Languages);
    }

    [Fact]
    public async Task Status_updates_when_new_fact_overrides()
    {
        var e = await Seed("X", "CUSA00001");
        await _repo.AddLanguageFactAsync(e, Ru(LanguageAspect.Voice, true, SourceTrust.Official, "store"));
        await _repo.AddLanguageFactAsync(e, Ru(LanguageAspect.Voice, false, SourceTrust.UserVerified, "me"));
        Assert.Empty(await _repo.SearchAsync(new GameQuery { RussianVoiceOnly = true }));
    }

    [Fact]
    public async Task Upsert_edition_by_cusa_is_idempotent_and_title_update_reindexes()
    {
        var g = await _repo.UpsertGameAsync(new Game { Title = "Old" });
        var a = await _repo.UpsertEditionAsync(new Edition { GameId = g, Cusa = CusaId.Parse("CUSA00001"), SizeBytes = 100 });
        var b = await _repo.UpsertEditionAsync(new Edition { GameId = g, Cusa = CusaId.Parse("CUSA00001") });
        Assert.Equal(a, b);
        Assert.Equal(100, (await _repo.FindEditionAsync(CusaId.Parse("CUSA00001")))!.SizeBytes);
        await _repo.UpsertGameAsync(new Game { Id = g, Title = "New Name" });
        Assert.Single(await _repo.SearchAsync(new GameQuery { Text = "new" }));
        Assert.Empty(await _repo.SearchAsync(new GameQuery { Text = "old" }));
    }
}
