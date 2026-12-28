// The little the two catalogues use of Avalonia and the MVVM toolkit, so this runs without them.
using System.Globalization;

namespace Avalonia.Media
{
    public readonly record struct Color(byte A, byte R, byte G, byte B)
    {
        public static Color FromArgb(byte a, byte r, byte g, byte b) => new(a, r, g, b);
        public static Color FromRgb(byte r, byte g, byte b) => new(255, r, g, b);
        public static Color Parse(string s)
        {
            var n = uint.Parse(s.AsSpan(1), NumberStyles.HexNumber, CultureInfo.InvariantCulture);
            return new(s.Length == 9 ? (byte)(n >> 24) : (byte)255, (byte)(n >> 16), (byte)(n >> 8), (byte)n);
        }
    }

    public static class Colors
    {
        public static Color White => new(255, 255, 255, 255);
        public static Color Black => new(255, 0, 0, 0);
    }
}

namespace CommunityToolkit.Mvvm.ComponentModel
{
    public class ObservableObject
    {
        protected void OnPropertyChanged(string name) { }
        protected bool SetProperty<T>(ref T field, T value) { field = value; return true; }
    }
}

namespace QuasselGlow.Appearance
{
    public sealed record WallpaperThemeColors(Avalonia.Media.Color Primary, Avalonia.Media.Color Secondary);
}
