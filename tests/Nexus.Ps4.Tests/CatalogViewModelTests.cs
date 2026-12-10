using Microsoft.Data.Sqlite;
using Nexus.Ps4.Catalog;
using Nexus.Ps4.Catalog.ViewModels;
using Nexus.Ps4.Core.Abstractions;
using Nexus.Ps4.Core.Models;
using Nexus.Ps4.CusaDb;
namespace Nexus.Ps4.Tests;

public sealed class CatalogViewModelTests : IDisposable
{
    private readonly SqliteConnection _keep;
    private readonly SqliteGameRepository _repo;
    public CatalogViewModelTests()
    {
        var cs = $"Data Source=v{Guid.NewGuid():N};Mode=Memory;Cache=Shared";
        _keep = new SqliteConnection(cs); _keep.Open();
        _repo = new SqliteGameRepository(cs);
    }
    public void Dispose() => _keep.Dispose();

    [Fact]
    public async Task Demo_seed_is_idempotent_and_marks_hint_as_unconfirmed()
    {
        await DemoData.SeedAsync(_repo);
        var n = (await _repo.SearchAsync(new GameQuery { Limit = 1000 })).Count;
        await DemoData.SeedAsync(_repo);
        Assert.Equal(n, (await _repo.SearchAsync(new GameQuery { Limit = 1000 })).Count);
        Assert.True(n > 5);
        Assert.All(await _repo.SearchAsync(new GameQuery { Limit = 1000 }), g => Assert.EndsWith("(демо)", g.Title));
        // Каждая игра в фильтре RU-озвучки действительно имеет издание с подтверждённой RU-озвучкой
        var ru = await _repo.SearchAsync(new GameQuery { RussianVoiceOnly = true, Limit = 1000 });
        Assert.NotEmpty(ru);
        Assert.All(ru, g => Assert.Equal(VerificationStatus.Confirmed, new GameCardViewModel(g).RuVoice));
    }

    [Fact]
    public async Task Preset_section_filters_and_locks()
    {
        await DemoData.SeedAsync(_repo);
        var vm = new CatalogViewModel(_repo, "RU", ruVoiceOnly: true);
        Assert.True(vm.LockedVoice);
        await vm.RefreshAsync();
        Assert.NotEmpty(vm.Games);
        Assert.All(vm.Games, g => Assert.Equal(VerificationStatus.Confirmed, g.RuVoice));
        var all = new CatalogViewModel(_repo, "All");
        await all.RefreshAsync();
        Assert.True(all.Games.Count > vm.Games.Count);
        Assert.Contains("Все жанры", all.Genres);
        Assert.True(all.Genres.Count > 1);
    }

    [Fact]
    public async Task Search_text_is_debounced_and_query_built()
    {
        await DemoData.SeedAsync(_repo);
        var vm = new CatalogViewModel(_repo, "All", debounce: TimeSpan.FromMilliseconds(10));
        vm.SearchText = "CUSA9";
        vm.SearchText = "демо";
        for (var i = 0; i < 100 && vm.Status == ""; i++) await Task.Delay(20);
        Assert.StartsWith("Найдено", vm.Status);
        vm.SelectedGenre = "Все жанры";
        Assert.Null(vm.BuildQuery().Genre);
        Assert.Equal("демо", vm.BuildQuery().Text);
    }

    [Fact]
    public void Card_shows_unconfirmed_when_no_data_and_best_of_editions()
    {
        var e1 = new Edition { Cusa = CusaId.Parse("CUSA00001"), Languages = [] };
        var e2 = new Edition { Cusa = CusaId.Parse("CUSA00002"), Languages = [new() { Language = "ru", Aspect = LanguageAspect.Voice, Present = true, SourceId = "s", Trust = SourceTrust.Official }] };
        Assert.Equal(VerificationStatus.Unconfirmed, new GameCardViewModel(new Game { Title = "a", Editions = [e1] }).RuVoice);
        var card = new GameCardViewModel(new Game { Title = "Some Game", Editions = [e1, e2] });
        Assert.Equal(VerificationStatus.Confirmed, card.RuVoice);
        Assert.Equal("SG", card.Initials);
        Assert.Equal("CUSA00001, CUSA00002", card.CusaList);
        Assert.Equal("нет подтверждённых", card.Editions[0].OtherLanguages);
    }

    [Fact]
    public async Task Shell_has_eight_sections()
    {
        var shell = new ShellViewModel(_repo);
        Assert.Equal(["Главная", "Каталог игр", "Русская озвучка", "Русские субтитры", "Моя библиотека", "Загрузки", "Подключение PS4", "Настройки"],
            shell.Items.Select(i => i.Title));
        await shell.InitializeAsync();
    }
}
