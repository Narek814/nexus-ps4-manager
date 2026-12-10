using Nexus.Ps4.Core.Models;
using Nexus.Ps4.Localization;
namespace Nexus.Ps4.Tests;
public class LocalizationResolverTests
{
    static LanguageFact F(bool present, SourceTrust t, string src = "s", int minutes = 0) => new()
    { Language = "ru", Aspect = LanguageAspect.Voice, Present = present, SourceId = src, Trust = t, ObservedAt = DateTimeOffset.UnixEpoch.AddMinutes(minutes) };

    [Fact] public void No_facts_is_unconfirmed() => Assert.Equal(VerificationStatus.Unconfirmed, LocalizationResolver.Resolve([]));
    [Fact] public void Hints_never_confirm() => Assert.Equal(VerificationStatus.Unconfirmed, LocalizationResolver.Resolve([F(true, SourceTrust.Hint, "sfo"), F(true, SourceTrust.Hint, "region")]));
    [Fact] public void Hints_never_mark_absent() => Assert.Equal(VerificationStatus.Unconfirmed, LocalizationResolver.Resolve([F(false, SourceTrust.Hint, "a"), F(false, SourceTrust.Hint, "b")]));
    [Fact] public void Single_community_is_unconfirmed() => Assert.Equal(VerificationStatus.Unconfirmed, LocalizationResolver.Resolve([F(true, SourceTrust.Community)]));
    [Fact] public void Two_agreeing_community_confirm() => Assert.Equal(VerificationStatus.Confirmed, LocalizationResolver.Resolve([F(true, SourceTrust.Community, "a"), F(true, SourceTrust.Community, "b")]));
    [Fact] public void Two_community_absent() => Assert.Equal(VerificationStatus.Absent, LocalizationResolver.Resolve([F(false, SourceTrust.Community, "a"), F(false, SourceTrust.Community, "b")]));
    [Fact] public void Conflicting_community_unconfirmed() => Assert.Equal(VerificationStatus.Unconfirmed, LocalizationResolver.Resolve([F(true, SourceTrust.Community, "a"), F(true, SourceTrust.Community, "b"), F(false, SourceTrust.Community, "c")]));
    [Fact] public void Official_wins_over_community() => Assert.Equal(VerificationStatus.Absent, LocalizationResolver.Resolve([F(true, SourceTrust.Community, "a"), F(true, SourceTrust.Community, "b"), F(false, SourceTrust.Official, "store")]));
    [Fact] public void Conflicting_official_unconfirmed() => Assert.Equal(VerificationStatus.Unconfirmed, LocalizationResolver.Resolve([F(true, SourceTrust.Official, "a"), F(false, SourceTrust.Official, "b")]));
    [Fact] public void User_check_wins_latest() => Assert.Equal(VerificationStatus.Confirmed, LocalizationResolver.Resolve([F(false, SourceTrust.Official, "store"), F(false, SourceTrust.UserVerified, "me", 1), F(true, SourceTrust.UserVerified, "me2", 2)]));

    [Fact]
    public void Summarize_groups_by_language_and_aspect()
    {
        var v = LocalizationResolver.Summarize([F(true, SourceTrust.Official), F(true, SourceTrust.Official) with { Aspect = LanguageAspect.Subtitles }, F(true, SourceTrust.Hint) with { Language = "EN" }]);
        Assert.Equal(3, v.Count);
        Assert.Contains(v, x => x.Language == "en" && x.Status == VerificationStatus.Unconfirmed);
    }
}
