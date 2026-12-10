using System.Collections.ObjectModel;
using CommunityToolkit.Mvvm.ComponentModel;
using CommunityToolkit.Mvvm.Input;
using Nexus.Ps4.Core.Abstractions;
using Nexus.Ps4.Core.Models;
namespace Nexus.Ps4.Catalog.ViewModels;

public sealed record Option<T>(string Title, T Value);

/// <summary>Каталог с поиском, фильтрами и сортировкой. Используется и для разделов «Русская озвучка/субтитры» с предустановленным фильтром.</summary>
public sealed partial class CatalogViewModel : ObservableObject
{
    private readonly IGameRepository _repo;
    private CancellationTokenSource? _cts;
    private readonly TimeSpan _debounce;

    public CatalogViewModel(IGameRepository repo, string title, bool ruVoiceOnly = false, bool ruSubtitlesOnly = false, TimeSpan? debounce = null)
    {
        _repo = repo;
        Title = title;
        _ruVoiceOnly = ruVoiceOnly;
        _ruSubtitlesOnly = ruSubtitlesOnly;
        _debounce = debounce ?? TimeSpan.FromMilliseconds(250);
        LockedVoice = ruVoiceOnly;
        LockedSubtitles = ruSubtitlesOnly;
    }

    public string Title { get; }
    public bool LockedVoice { get; }
    public bool LockedSubtitles { get; }
    public ObservableCollection<GameCardViewModel> Games { get; } = [];

    public IReadOnlyList<Option<GameSort>> Sorts { get; } =
        [new("По названию", GameSort.Title), new("Сначала новые", GameSort.ReleaseYearDesc), new("Сначала старые", GameSort.ReleaseYearAsc)];
    public IReadOnlyList<Option<Region?>> Regions { get; } =
        [new("Все регионы", null), .. Enum.GetValues<Region>().Where(r => r != Region.Unknown).Select(r => new Option<Region?>(LanguageNames.Of(r), r))];
    public ObservableCollection<string> Genres { get; } = ["Все жанры"];

    [ObservableProperty] private string _searchText = "";
    [ObservableProperty] private Option<GameSort>? _selectedSort;
    [ObservableProperty] private Option<Region?>? _selectedRegion;
    [ObservableProperty] private string _selectedGenre = "Все жанры";
    [ObservableProperty] private bool _ruVoiceOnly;
    [ObservableProperty] private bool _ruSubtitlesOnly;
    [ObservableProperty] private GameCardViewModel? _selectedGame;
    [ObservableProperty] private bool _isBusy;
    [ObservableProperty] private string _status = "";

    partial void OnSearchTextChanged(string value) => _ = RefreshAsync(debounced: true);
    partial void OnSelectedSortChanged(Option<GameSort>? value) => _ = RefreshAsync();
    partial void OnSelectedRegionChanged(Option<Region?>? value) => _ = RefreshAsync();
    partial void OnSelectedGenreChanged(string value) => _ = RefreshAsync();
    partial void OnRuVoiceOnlyChanged(bool value) => _ = RefreshAsync();
    partial void OnRuSubtitlesOnlyChanged(bool value) => _ = RefreshAsync();

    public GameQuery BuildQuery() => new()
    {
        Text = string.IsNullOrWhiteSpace(SearchText) ? null : SearchText,
        Sort = SelectedSort?.Value ?? GameSort.Title,
        Region = SelectedRegion?.Value,
        Genre = SelectedGenre == "Все жанры" ? null : SelectedGenre,
        RussianVoiceOnly = RuVoiceOnly,
        RussianSubtitlesOnly = RuSubtitlesOnly,
    };

    [RelayCommand]
    public Task RefreshAsync() => RefreshAsync(debounced: false);

    [RelayCommand]
    private void CloseDetails() => SelectedGame = null;

    private async Task RefreshAsync(bool debounced)
    {
        _cts?.Cancel();
        var cts = _cts = new CancellationTokenSource();
        try
        {
            if (debounced) await Task.Delay(_debounce, cts.Token);
            IsBusy = true;
            var games = await _repo.SearchAsync(BuildQuery(), cts.Token);
            if (cts.IsCancellationRequested) return;
            Games.Clear();
            foreach (var g in games) Games.Add(new GameCardViewModel(g));
            foreach (var genre in games.Select(g => g.Genre).OfType<string>().Distinct().Where(x => !Genres.Contains(x)).Order()) Genres.Add(genre);
            Status = Games.Count == 0 ? "Ничего не найдено" : $"Найдено: {Games.Count}";
        }
        catch (OperationCanceledException) { }
        finally { if (_cts == cts) IsBusy = false; }
    }
}
