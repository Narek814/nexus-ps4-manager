using Nexus.Ps4.Core.Models;
namespace Nexus.Ps4.Tests;
public class CusaIdTests
{
    [Theory]
    [InlineData("CUSA00419", "CUSA00419")]
    [InlineData(" cusa-00419 ", "CUSA00419")]
    public void Parses_and_normalizes(string input, string expected) => Assert.Equal(expected, CusaId.Parse(input).Value);

    [Theory]
    [InlineData(null)] [InlineData("")] [InlineData("CUSA0041")] [InlineData("CUSA004190")] [InlineData("PPSA01234")] [InlineData("CUSAABCDE")]
    public void Rejects_invalid(string? input) => Assert.False(CusaId.TryParse(input, out _));
}
