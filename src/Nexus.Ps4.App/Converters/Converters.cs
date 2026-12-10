using System.Globalization;
using System.Windows;
using System.Windows.Data;
using System.Windows.Media;
using Nexus.Ps4.Catalog;
using Nexus.Ps4.Core.Models;

namespace Nexus.Ps4.App.Converters;

/// <summary>Статус → цвет значка: зелёный / серый / красный.</summary>
public sealed class StatusBrushConverter : IValueConverter
{
    private static readonly Brush Ok = Freeze(new SolidColorBrush(Color.FromRgb(0x3F, 0xB9, 0x50)));
    private static readonly Brush Unknown = Freeze(new SolidColorBrush(Color.FromRgb(0x6B, 0x72, 0x80)));
    private static readonly Brush No = Freeze(new SolidColorBrush(Color.FromRgb(0xD9, 0x4A, 0x4A)));
    public object Convert(object value, Type t, object p, CultureInfo c) => value switch
    { VerificationStatus.Confirmed => Ok, VerificationStatus.Absent => No, _ => Unknown };
    public object ConvertBack(object v, Type t, object p, CultureInfo c) => throw new NotSupportedException();
    private static Brush Freeze(Brush b) { b.Freeze(); return b; }
}

public sealed class StatusTextConverter : IValueConverter
{
    public object Convert(object value, Type t, object p, CultureInfo c) =>
        value is VerificationStatus s ? (p is string prefix ? $"{prefix}: " : "") + LanguageNames.Of(s) : "";
    public object ConvertBack(object v, Type t, object p, CultureInfo c) => throw new NotSupportedException();
}

/// <summary>Оттенок → градиент заглушки обложки.</summary>
public sealed class HueBrushConverter : IValueConverter
{
    public object Convert(object value, Type t, object p, CultureInfo c)
    {
        var h = value is int i ? i : 220;
        var b = new LinearGradientBrush(Hsl(h, 0.55, 0.38), Hsl((h + 40) % 360, 0.6, 0.18), 45);
        b.Freeze();
        return b;
    }
    public object ConvertBack(object v, Type t, object p, CultureInfo c) => throw new NotSupportedException();

    private static Color Hsl(double h, double s, double l)
    {
        double q = l < .5 ? l * (1 + s) : l + s - l * s, pp = 2 * l - q;
        byte F(double tt) { tt = (tt % 1 + 1) % 1; var v = tt < 1d / 6 ? pp + (q - pp) * 6 * tt : tt < .5 ? q : tt < 2d / 3 ? pp + (q - pp) * (2d / 3 - tt) * 6 : pp; return (byte)(v * 255); }
        return Color.FromRgb(F(h / 360 + 1d / 3), F(h / 360), F(h / 360 - 1d / 3));
    }
}

public sealed class NullToCollapsedConverter : IValueConverter
{
    public object Convert(object value, Type t, object p, CultureInfo c) => value is null ? Visibility.Collapsed : Visibility.Visible;
    public object ConvertBack(object v, Type t, object p, CultureInfo c) => throw new NotSupportedException();
}

public sealed class InverseBoolConverter : IValueConverter
{
    public object Convert(object value, Type t, object p, CultureInfo c) => value is not true;
    public object ConvertBack(object value, Type t, object p, CultureInfo c) => value is not true;
}
