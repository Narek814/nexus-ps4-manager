using System.Security.Cryptography;
using System.Text;

namespace Nexus.Ps4.Metadata;

/// <summary>Скачивает обложки в локальную папку; повторно не скачивает. Принимает только http(s) и изображения разумного размера.</summary>
public sealed class CoverCache(HttpClient http, string directory)
{
    public const long MaxBytes = 10 * 1024 * 1024;

    public async Task<string?> GetAsync(string? url, CancellationToken ct = default)
    {
        if (string.IsNullOrWhiteSpace(url)) return null;
        if (File.Exists(url)) return url; // уже локальный файл
        if (!Uri.TryCreate(url, UriKind.Absolute, out var uri) || uri.Scheme is not ("http" or "https")) return null;

        Directory.CreateDirectory(directory);
        var name = Convert.ToHexString(SHA256.HashData(Encoding.UTF8.GetBytes(uri.AbsoluteUri)))[..32];
        var ext = Path.GetExtension(uri.AbsolutePath).ToLowerInvariant() is ".png" or ".webp" or ".jpg" or ".jpeg" ? Path.GetExtension(uri.AbsolutePath).ToLowerInvariant() : ".jpg";
        var path = Path.Combine(directory, name + ext);
        if (File.Exists(path)) return path;

        using var resp = await http.GetAsync(uri, HttpCompletionOption.ResponseHeadersRead, ct);
        if (!resp.IsSuccessStatusCode) return null;
        if (resp.Content.Headers.ContentType?.MediaType is { } mt && !mt.StartsWith("image/")) return null;
        if (resp.Content.Headers.ContentLength > MaxBytes) return null;

        var tmp = path + ".part";
        await using (var src = await resp.Content.ReadAsStreamAsync(ct))
        await using (var dst = File.Create(tmp))
        {
            var buf = new byte[81920];
            long total = 0; int n;
            while ((n = await src.ReadAsync(buf, ct)) > 0)
            {
                total += n;
                if (total > MaxBytes) { dst.Close(); File.Delete(tmp); return null; }
                await dst.WriteAsync(buf.AsMemory(0, n), ct);
            }
        }
        File.Move(tmp, path, overwrite: true);
        return path;
    }
}
