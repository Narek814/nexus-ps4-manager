using System.Text.RegularExpressions;

namespace Nexus.Ps4.Core.Models;

/// <summary>Идентификатор издания PS4: CUSA + 5 цифр (например, CUSA00419). Нормализуется к верхнему регистру.</summary>
public readonly partial record struct CusaId
{
    public string Value { get; }
    private CusaId(string value) => Value = value;

    public static bool TryParse(string? input, out CusaId id)
    {
        id = default;
        if (string.IsNullOrWhiteSpace(input)) return false;
        var s = input.Trim().ToUpperInvariant().Replace("-", "").Replace(" ", "");
        if (!Pattern().IsMatch(s)) return false;
        id = new CusaId(s);
        return true;
    }

    public static CusaId Parse(string input) =>
        TryParse(input, out var id) ? id : throw new FormatException($"Некорректный CUSA ID: '{input}'");

    public override string ToString() => Value;

    [GeneratedRegex("^CUSA\\d{5}$")]
    private static partial Regex Pattern();
}
