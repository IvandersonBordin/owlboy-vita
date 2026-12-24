using System.Security.Cryptography;
using System.Text;
namespace Cs2Cpp;

// Port-only source edits, applied in memory before compiling (the game source stays untouched), in file-name order.
// Format of port/edits/*.txt (publishable: it holds no game text), repeated per edit, '#' lines between edits are comments:
//   EDIT <path relative to the decompiled root>
//   SPAN <chars> <lines> <rolling hash, hex> <sha256 prefix, hex>
//   =N or =N-M      copy lines N..M of the span (1-based)
//   +<text>         one new line: our own text; $(L) = span line L, $(L:a-b) = its columns a..b (1-based, inclusive),
//                   $$ = '$', $s = space, $t = tab
//   END
// The span is the only substring of the current text (after the edits before it) with that length and both hashes; it is
// replaced by the template lines joined by '\n'. tools/edits_convert.py wrote these from the old local FIND/REPLACE patches,
// which are still read here (FILE / FIND <lines> / REPLACE <lines> / END) for comparison.
static class Patches
{
    const ulong B = 1099511628211;

    public sealed class Edit
    {
        public string File = "", Find, Replace = "", Source = "";
        public int Length; public ulong Rk; public string Sha; public List<string> Template;
        public bool Applied;
    }

    public static List<Edit> Read(string dir)
    {
        var edits = new List<Edit>();
        if (!Directory.Exists(dir)) return edits;
        foreach (var path in Directory.GetFiles(dir, "*.txt").OrderBy(p => p, StringComparer.Ordinal))
        {
            Edit cur = null;
            string mode = null;
            var buf = new List<string>();
            foreach (var line in System.IO.File.ReadAllLines(path))
            {
                if (line.StartsWith("EDIT ") && mode == null)
                {
                    cur = new Edit { File = line[5..].Trim(), Source = Path.GetFileName(path), Template = new List<string>() };
                    mode = "EDIT";
                }
                else if (mode == "EDIT")
                {
                    if (line.StartsWith("SPAN "))
                    {
                        var f = line.Split(' ');
                        cur.Length = int.Parse(f[1]); cur.Rk = Convert.ToUInt64(f[3], 16); cur.Sha = f[4];
                    }
                    else if (line == "END")
                    {
                        if (cur.Sha == null) throw new Exception($"{path}: edit of {cur.File} without SPAN");
                        edits.Add(cur); mode = null;
                    }
                    else if (line.StartsWith('=') || line.StartsWith('+')) cur.Template.Add(line);
                    else throw new Exception($"{path}: unknown line in edit of {cur.File}: {line}");
                }
                else if (line.StartsWith("FILE "))
                {
                    cur = new Edit { File = line[5..].Trim().Replace('\\', '/'), Source = Path.GetFileName(path), Find = "" };
                    mode = null;
                }
                else if (line == "FIND" || line == "REPLACE" || line == "END")
                {
                    if (cur == null) throw new Exception($"{path}: {line} without FILE");
                    if (mode == "FIND") cur.Find = string.Join("\n", buf);
                    if (mode == "REPLACE") cur.Replace = string.Join("\n", buf);
                    buf.Clear();
                    mode = line == "END" ? null : line;
                    if (line == "END") edits.Add(cur);
                }
                else if (mode != null) buf.Add(line);
            }
            if (mode == "EDIT") throw new Exception($"{path}: edit of {cur.File} without END");
        }
        return edits;
    }

    public static string Apply(List<Edit> edits, string coreDir, string path, string text)
    {
        var rel = Path.GetRelativePath(coreDir, path).Replace('\\', '/');
        foreach (var e in edits.Where(e => e.File == rel))
        {
            var normalized = text.Replace("\r\n", "\n");
            if (e.Template != null)
            {
                var hits = Find(normalized, e);
                if (hits.Count == 0) throw new Exception($"edit {e.Source}: span {e.Sha} not found in {rel} (another game version?)");
                if (hits.Count > 1) throw new Exception($"edit {e.Source}: span {e.Sha} is ambiguous in {rel}");
                int s = hits[0];
                text = normalized[..s] + Expand(e, normalized.Substring(s, e.Length)) + normalized[(s + e.Length)..];
                e.Applied = true;
                continue;
            }
            int at = normalized.IndexOf(e.Find, StringComparison.Ordinal);
            if (at < 0) throw new Exception($"patch {e.Source}: text not found in {rel}:\n{e.Find}");
            if (normalized.IndexOf(e.Find, at + 1, StringComparison.Ordinal) >= 0)
                throw new Exception($"patch {e.Source}: text is ambiguous in {rel}:\n{e.Find}");
            text = normalized[..at] + e.Replace + normalized[(at + e.Find.Length)..];
            e.Applied = true;
        }
        return text;
    }

    static string Sha(string s) => Convert.ToHexString(SHA256.HashData(Encoding.UTF8.GetBytes(s)))[..16].ToLowerInvariant();

    // Rabin-Karp over UTF-16 units: candidates by the rolling hash, confirmed by sha256.
    static List<int> Find(string text, Edit e)
    {
        var hits = new List<int>();
        int n = e.Length;
        if (n == 0 || n > text.Length) return hits;
        ulong top = 1, h = 0;
        for (int i = 1; i < n; i++) top *= B;
        for (int i = 0; i < n; i++) h = h * B + text[i];
        for (int i = 0; ; i++)
        {
            if (h == e.Rk && Sha(text.Substring(i, n)) == e.Sha) hits.Add(i);
            if (i + n >= text.Length) break;
            h = (h - text[i] * top) * B + text[i + n];
        }
        return hits;
    }

    static string Expand(Edit e, string span)
    {
        var fl = span.Split('\n');
        var lines = new List<string>();
        foreach (var t in e.Template)
        {
            if (t[0] == '=')
            {
                var r = t[1..].Split('-');
                int a = int.Parse(r[0]), b = r.Length > 1 ? int.Parse(r[1]) : a;
                for (int i = a; i <= b; i++) lines.Add(fl[i - 1]);
                continue;
            }
            var sb = new StringBuilder();
            for (int i = 1; i < t.Length; i++)
            {
                char c = t[i];
                if (c != '$') { sb.Append(c); continue; }
                char d = t[++i];
                if (d == '$') sb.Append('$');
                else if (d == 's') sb.Append(' ');
                else if (d == 't') sb.Append('\t');
                else if (d == '(')
                {
                    int j = t.IndexOf(')', i);
                    var r = t[(i + 1)..j].Split(':');
                    var src = fl[int.Parse(r[0]) - 1];
                    if (r.Length > 1)
                    {
                        var c2 = r[1].Split('-');
                        int a = int.Parse(c2[0]), b = int.Parse(c2[1]);
                        src = src.Substring(a - 1, b - a + 1);
                    }
                    sb.Append(src);
                    i = j;
                }
                else throw new Exception($"edit {e.Source}: bad escape ${d} in {t}");
            }
            lines.Add(sb.ToString());
        }
        return string.Join("\n", lines);
    }

    public static void CheckAllApplied(List<Edit> edits)
    {
        foreach (var e in edits.Where(e => !e.Applied))
            throw new Exception($"patch {e.Source}: file {e.File} not found");
    }
}
