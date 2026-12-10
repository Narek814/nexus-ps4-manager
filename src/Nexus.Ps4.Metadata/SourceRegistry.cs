using System.Reflection;
using System.Runtime.Loader;
using Nexus.Ps4.Core.Abstractions;

namespace Nexus.Ps4.Metadata;

/// <summary>
/// Список источников. Встроенные регистрируются кодом; сторонние — сборки *.dll в папке plugins,
/// содержащие публичные классы с конструктором без параметров, реализующие IMetadataSource / ILocalizationSource.
/// </summary>
public sealed class SourceRegistry
{
    private readonly List<object> _sources = [];
    private readonly HashSet<string> _disabled = new(StringComparer.OrdinalIgnoreCase);
    public List<string> LoadErrors { get; } = [];

    public void Add(object source)
    {
        if (source is not (IMetadataSource or ILocalizationSource)) throw new ArgumentException("Не источник", nameof(source));
        var id = IdOf(source);
        _sources.RemoveAll(s => IdOf(s) == id);
        _sources.Add(source);
    }

    public void SetEnabled(string id, bool enabled) { if (enabled) _disabled.Remove(id); else _disabled.Add(id); }
    public bool IsEnabled(string id) => !_disabled.Contains(id);

    public IReadOnlyList<object> All => _sources;
    public IEnumerable<IMetadataSource> Metadata => _sources.OfType<IMetadataSource>().Where(s => IsEnabled(s.Id));
    public IEnumerable<ILocalizationSource> Localization => _sources.OfType<ILocalizationSource>().Where(s => IsEnabled(s.Id));

    public static string IdOf(object s) => s switch { IMetadataSource m => m.Id, ILocalizationSource l => l.Id, _ => "" };
    public static string NameOf(object s) => s switch { IMetadataSource m => m.DisplayName, ILocalizationSource l => l.DisplayName, _ => "" };

    public void LoadPlugins(string directory)
    {
        if (!Directory.Exists(directory)) return;
        foreach (var dll in Directory.EnumerateFiles(directory, "*.dll"))
        {
            try
            {
                // Контекст по умолчанию: плагин видит тот же Nexus.Ps4.Core, что и приложение (иначе интерфейсы не совпадут).
                var asm = AssemblyLoadContext.Default.LoadFromAssemblyPath(Path.GetFullPath(dll));
                foreach (var t in asm.GetExportedTypes())
                {
                    if (t.IsAbstract || t.GetConstructor(Type.EmptyTypes) is null) continue;
                    if (!typeof(IMetadataSource).IsAssignableFrom(t) && !typeof(ILocalizationSource).IsAssignableFrom(t)) continue;
                    Add(Activator.CreateInstance(t)!);
                }
            }
            catch (Exception ex) when (ex is BadImageFormatException or FileLoadException or ReflectionTypeLoadException or TargetInvocationException or TypeLoadException)
            {
                LoadErrors.Add($"{Path.GetFileName(dll)}: {ex.Message}");
            }
        }
    }
}
