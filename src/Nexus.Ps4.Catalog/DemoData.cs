using Nexus.Ps4.Core.Abstractions;
using Nexus.Ps4.Core.Models;
namespace Nexus.Ps4.Catalog;

/// <summary>
/// Вымышленные игры для проверки интерфейса. Названия и CUSA ненастоящие (диапазон CUSA9xxxx),
/// чтобы не выдавать выдуманные данные о локализации реальных изданий за факт.
/// </summary>
public static class DemoData
{
    public const string SourceId = "demo";

    public static async Task SeedAsync(IGameRepository repo)
    {
        if ((await repo.SearchAsync(new GameQuery { Limit = 1 })).Count > 0) return;
        var rnd = new Random(42);
        string[] genres = ["Экшен", "RPG", "Гонки", "Хоррор", "Платформер", "Стратегия", "Спорт"];
        string[] a = ["Тёмный", "Звёздный", "Последний", "Neon", "Iron", "Silent", "Хроники", "Shadow"];
        string[] b = ["Рубеж", "Legacy", "Горизонт", "Drift", "Протокол", "Kingdom", "Пустошь", "Echo"];
        var n = 0;
        foreach (var x in a)
        foreach (var y in b)
        {
            if (rnd.NextDouble() < 0.5) continue;
            n++;
            var gameId = await repo.UpsertGameAsync(new Game
            {
                Title = $"{x} {y} (демо)",
                Genre = genres[rnd.Next(genres.Length)],
                ReleaseYear = 2014 + rnd.Next(10),
                Description = "Демонстрационная запись для проверки интерфейса. Не является реальной игрой.",
            });
            var editions = 1 + rnd.Next(2);
            for (var i = 0; i < editions; i++)
            {
                var region = i == 0 ? Region.Europe : Region.America;
                var edId = await repo.UpsertEditionAsync(new Edition
                {
                    GameId = gameId, Cusa = CusaId.Parse($"CUSA9{n:000}{i}"), Region = region,
                    SizeBytes = (long)(rnd.Next(2, 60) * (double)(1L << 30)), Source = SourceId,
                });
                // У каждого издания свой набор: так видно, что язык привязан к CUSA, а не к игре.
                var kind = rnd.Next(4);
                if (kind == 0) continue; // нет данных → «Не подтверждено»
                var trust = kind == 1 ? SourceTrust.Hint : SourceTrust.Official;
                var ruVoice = region == Region.Europe && rnd.NextDouble() < 0.6;
                await Fact(repo, edId, "ru", LanguageAspect.Voice, ruVoice, trust);
                await Fact(repo, edId, "ru", LanguageAspect.Subtitles, ruVoice || rnd.NextDouble() < 0.5, trust);
                await Fact(repo, edId, "ru", LanguageAspect.Interface, ruVoice || rnd.NextDouble() < 0.5, trust);
                await Fact(repo, edId, "en", LanguageAspect.Voice, true, trust);
                await Fact(repo, edId, rnd.NextDouble() < 0.5 ? "de" : "fr", LanguageAspect.Voice, true, trust);
            }
        }
    }

    private static Task Fact(IGameRepository r, long ed, string lang, LanguageAspect a, bool present, SourceTrust t) =>
        r.AddLanguageFactAsync(ed, new LanguageFact { Language = lang, Aspect = a, Present = present, SourceId = SourceId, Trust = t, Note = "демо" });
}
