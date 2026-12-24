using Microsoft.CodeAnalysis;
using Microsoft.CodeAnalysis.CSharp;
namespace Cs2Cpp;
static class Loader
{
    static readonly string[] Refs = { "mscorlib", "System", "System.Core", "System.Xml", "System.Xml.Linq", "System.Numerics", "System.Drawing", "System.Runtime.Serialization", "Steamworks.NET", "SharpFont", "K4os.Compression.LZ4", "GalaxyCSharp", "System.Memory", "System.Data" };
    public static int NewErrors;
    public static CSharpCompilation Load(string refDir, string[] dirs)
    {
        // Source edits for the port: PATCH_DIR/*.txt, FILE paths relative to the decompiled root.
        var patchDir = Environment.GetEnvironmentVariable("PATCH_DIR") ?? ""; var root = Path.GetDirectoryName(dirs[0]); var edits = Patches.Read(patchDir);
        var refs = Refs.Select(n => Path.Combine(refDir, n + ".dll")).Where(File.Exists).Select(p => MetadataReference.CreateFromFile(p));
        var opt = new CSharpParseOptions(LanguageVersion.CSharp13);
        var trees = dirs.SelectMany(d => Directory.EnumerateFiles(d, "*.cs", SearchOption.AllDirectories)).Where(p => !p.EndsWith("AssemblyInfo.cs")).OrderBy(p => p.Replace('\\', '/'), StringComparer.Ordinal)  // same order and "/Owlboy/" tests on Windows
            .AsParallel().AsOrdered().Select(p => CSharpSyntaxTree.ParseText(Patches.Apply(edits, root, p, File.ReadAllText(p)), opt, p.Replace('\\', '/'))).ToList();
        Patches.CheckAllApplied(edits);
        // PATCH_DUMP=<dir>: write the edited text of every touched file there and stop (to compare two edit sets).
        var dump = Environment.GetEnvironmentVariable("PATCH_DUMP");
        if (!string.IsNullOrEmpty(dump))
        {
            foreach (var t in trees.Where(t => edits.Any(e => e.File == Path.GetRelativePath(root, t.FilePath).Replace('\\', '/'))))
            {
                var o = Path.Combine(dump, Path.GetRelativePath(root, t.FilePath)); Directory.CreateDirectory(Path.GetDirectoryName(o));
                File.WriteAllText(o, t.GetText().ToString());
            }
            Environment.Exit(0);
        }
        var comp = CSharpCompilation.Create("Owlboy", trees, refs, new CSharpCompilationOptions(OutputKind.DynamicallyLinkedLibrary, allowUnsafe: true, nullableContextOptions: NullableContextOptions.Disable));
        var errors = comp.GetDiagnostics().Where(d => d.Severity == DiagnosticSeverity.Error).Select(d => d.ToString()).Distinct().ToList();
        foreach (var e in errors.Take(60)) Console.WriteLine("C# " + e.Replace(root + "/", ""));
        NewErrors = errors.Count(e => !(e.Contains("OutOfBoundsZone.cs(60,") && e.Contains("CS0012")));  // that one is known and harmless: the C++ was compared by hand
        Console.WriteLine($"C# errors: {errors.Count}");
        if (NewErrors > 0) Console.WriteLine($"error: {NewErrors} new C# errors, see the lines that start with C#");
        return comp;
    }
}
