using Nexus.Ps4.Core.Models;
namespace Nexus.Ps4.Catalog;

public static class LanguageNames
{
    private static readonly Dictionary<string, string> Names = new(StringComparer.OrdinalIgnoreCase)
    {
        ["ru"] = "Русский", ["en"] = "Английский", ["de"] = "Немецкий", ["fr"] = "Французский", ["es"] = "Испанский",
        ["it"] = "Итальянский", ["pl"] = "Польский", ["pt"] = "Португальский", ["ja"] = "Японский", ["zh"] = "Китайский",
        ["ko"] = "Корейский", ["uk"] = "Украинский", ["tr"] = "Турецкий", ["nl"] = "Нидерландский",
    };
    public static string Of(string code) => Names.TryGetValue(code, out var n) ? n : code.ToUpperInvariant();

    public static string Of(LanguageAspect a) => a switch
    { LanguageAspect.Voice => "Озвучка", LanguageAspect.Subtitles => "Субтитры", _ => "Интерфейс" };

    public static string Of(VerificationStatus s) => s switch
    { VerificationStatus.Confirmed => "Подтверждено", VerificationStatus.Absent => "Отсутствует", _ => "Не подтверждено" };

    public static string Of(Region r) => r switch
    {
        Region.Europe => "Европа", Region.America => "Америка", Region.Asia => "Азия",
        Region.Japan => "Япония", Region.Russia => "Россия", _ => "Неизвестно",
    };

    public static string Size(long? bytes) => bytes switch
    {
        null => "неизвестно",
        >= 1L << 30 => $"{bytes.Value / (double)(1L << 30):0.0} ГБ",
        >= 1L << 20 => $"{bytes.Value / (double)(1L << 20):0} МБ",
        _ => $"{bytes.Value / 1024.0:0} КБ",
    };
}
