using CommunityToolkit.Mvvm.ComponentModel;
using Nexus.Ps4.Core.Abstractions;
namespace Nexus.Ps4.Catalog.ViewModels;

public sealed record NavItem(string Title, string Icon, object Page);

/// <summary>Раздел, который появится на следующих этапах.</summary>
public sealed record PlaceholderViewModel(string Title, string Text);

public sealed partial class HomeViewModel(IGameRepository repo) : ObservableObject
{
    [ObservableProperty] private IReadOnlyList<GameCardViewModel> _recent = [];
    [ObservableProperty] private IReadOnlyList<GameCardViewModel> _russianVoice = [];
    [ObservableProperty] private int _total;

    public async Task LoadAsync()
    {
        var all = await repo.SearchAsync(new GameQuery { Sort = GameSort.ReleaseYearDesc, Limit = 1000 });
        Total = all.Count;
        Recent = all.Take(8).Select(g => new GameCardViewModel(g)).ToList();
        RussianVoice = (await repo.SearchAsync(new GameQuery { RussianVoiceOnly = true, Limit = 8 })).Select(g => new GameCardViewModel(g)).ToList();
    }
}

public sealed partial class ShellViewModel : ObservableObject
{
    public ShellViewModel(IGameRepository repo)
    {
        Home = new HomeViewModel(repo);
        Items =
        [
            new("Главная", "", Home),
            new("Каталог игр", "", new CatalogViewModel(repo, "Каталог игр")),
            new("Русская озвучка", "", new CatalogViewModel(repo, "Русская озвучка", ruVoiceOnly: true)),
            new("Русские субтитры", "", new CatalogViewModel(repo, "Русские субтитры", ruSubtitlesOnly: true)),
            new("Моя библиотека", "", new PlaceholderViewModel("Моя библиотека", "Импорт собственных PKG и управление файлами — этап 5.")),
            new("Загрузки", "", new PlaceholderViewModel("Загрузки", "Менеджер HTTP/HTTPS-загрузок с паузой и продолжением — этап 5.")),
            new("Подключение PS4", "", new PlaceholderViewModel("Подключение PS4", "Поиск консоли, проверка HEN 13.52 и передача PKG — этап 6.")),
            new("Настройки", "", new PlaceholderViewModel("Настройки", "Папки, источники метаданных, параметры загрузок.")),
        ];
        _selected = Items[0];
    }

    public HomeViewModel Home { get; }
    public IReadOnlyList<NavItem> Items { get; }
    [ObservableProperty] private NavItem _selected;

    partial void OnSelectedChanged(NavItem value)
    {
        switch (value.Page)
        {
            case HomeViewModel h: _ = h.LoadAsync(); break;
            case CatalogViewModel c: _ = c.RefreshAsync(); break;
        }
    }

    public Task InitializeAsync() => Home.LoadAsync();
}
