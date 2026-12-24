// Decompiles the user's own copy for local translation (never publish the output). args: <dll> <refs dir> <out dir>
using ICSharpCode.Decompiler; using ICSharpCode.Decompiler.CSharp; using ICSharpCode.Decompiler.CSharp.ProjectDecompiler; using ICSharpCode.Decompiler.Metadata;
var s = new DecompilerSettings(LanguageVersion.CSharp12_0) { ThrowOnAssemblyResolveErrors = false, QueryExpressions = false, Ranges = false, UseNestedDirectoriesForNamespaces = false, NativeIntegers = false, FileScopedNamespaces = true };
var f = new PEFile(args[0]); var r = new UniversalAssemblyResolver(args[0], false, f.DetectTargetFrameworkId()); r.AddSearchDirectory(args[1]);
Directory.CreateDirectory(args[2]); new WholeProjectDecompiler(s, r, null, r, null).DecompileProject(f, args[2]); Console.WriteLine(Path.GetFileName(args[0]) + " ok");
