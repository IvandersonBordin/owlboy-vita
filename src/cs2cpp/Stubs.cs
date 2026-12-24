using System.Text;
using System.Text.RegularExpressions;
using Microsoft.CodeAnalysis;
using Microsoft.CodeAnalysis.CSharp;
using Microsoft.CodeAnalysis.CSharp.Syntax;
namespace Cs2Cpp;
// Declarations only, for external types the game uses and the Zelda runtime lacks. Lets the C++ compiler judge the translation itself.
static class Stubs
{
    public static void Run(CSharpCompilation comp, string outFile, string headerDirs)
    {
        var have = new HashSet<string>(StringComparer.Ordinal);
        foreach (var f in headerDirs.Split(Path.PathSeparator).SelectMany(d => Directory.GetFiles(d, "*.h")))
        {
            var ns = new Stack<(string, int)>(); int depth = 0;
            foreach (var raw in File.ReadLines(f))
            {
                var l = Regex.Replace(raw, "//.*|\"[^\"]*\"", "");
                var m = Regex.Match(l, @"^\s*(?:inline )?namespace ([\w:]+)\s*\{");
                if (m.Success) ns.Push((m.Groups[1].Value, depth));
                foreach (Match d in Regex.Matches(l, @"\b(?:struct|class|using|enum class)\s+(\w+)\b(?!\s*::)"))
                    have.Add(string.Join("::", ns.Reverse().Select(x => x.Item1)) + "::" + d.Groups[1].Value);
                foreach (Match d in Regex.Matches(l, @"^\s*RT_EXCEPTION\((\w+)")) have.Add("System::" + d.Groups[1].Value);
                depth += l.Count(c => c == '{') - l.Count(c => c == '}');
                while (ns.Count > 0 && depth <= ns.Peek().Item2) ns.Pop();
            }
        }
        var used = new Dictionary<INamedTypeSymbol, HashSet<ISymbol>>(SymbolEqualityComparer.Default);
        var work = new Queue<INamedTypeSymbol>(); var existingMembers = new SortedSet<string>(StringComparer.Ordinal);
        bool Ext(ISymbol s) => s?.ContainingAssembly != null && !SymbolEqualityComparer.Default.Equals(s.ContainingAssembly, comp.Assembly);
        bool Has(INamedTypeSymbol t) => have.Contains((Names.NamespacePrefix(t.ContainingNamespace) + Names.FlatName(t)).TrimStart(':'));
        void Type(ITypeSymbol t0)
        {
            switch (t0) { case IArrayTypeSymbol a: Type(a.ElementType); return; case IPointerTypeSymbol p: Type(p.PointedAtType); return; }
            if (t0 is not INamedTypeSymbol t) return;
            foreach (var a in t.TypeArguments) if (a is not ITypeParameterSymbol) Type(a);
            t = t.OriginalDefinition;
            if (t.TypeKind == TypeKind.Delegate) { Type(t.DelegateInvokeMethod.ReturnType); foreach (var p in t.DelegateInvokeMethod.Parameters) Type(p.Type); return; }
            if (!Ext(t) || t.IsTupleType || t.SpecialType is >= SpecialType.System_Object and <= SpecialType.System_UIntPtr || t.SpecialType == SpecialType.System_Nullable_T || t.TypeKind == TypeKind.Error || used.ContainsKey(t)) return;
            used[t] = new(SymbolEqualityComparer.Default); work.Enqueue(t);
        }
        void Member(ISymbol s)
        {
            if (s is IMethodSymbol { ReducedFrom: not null } r) s = r.ReducedFrom;
            if (s is IMethodSymbol { AssociatedSymbol: not null } acc) s = acc.AssociatedSymbol;
            s = s.OriginalDefinition;
            if (!Ext(s) || s.ContainingType == null || s.ContainingType.IsTupleType) return;
            Type(s.ContainingType);
            if (used.TryGetValue(s.ContainingType.OriginalDefinition, out var set)) set.Add(s);
        }
        foreach (var tree in comp.SyntaxTrees)
        {
            var model = comp.GetSemanticModel(tree);
            foreach (var n in tree.GetRoot().DescendantNodes())
            {
                var s = n is ExpressionSyntax ? model.GetSymbolInfo(n).Symbol : null;
                if (s is INamedTypeSymbol t) Type(t); else if (s is IMethodSymbol or IPropertySymbol or IFieldSymbol or IEventSymbol) Member(s);
                if (n is ExpressionSyntax) Type(model.GetTypeInfo(n).Type);
                if (n is MemberDeclarationSyntax) switch (model.GetDeclaredSymbol(n)) { case IMethodSymbol { OverriddenMethod: not null } m: Member(m.OverriddenMethod); break; case IPropertySymbol { OverriddenProperty: not null } p: Member(p.OverriddenProperty); break; }
            }
        }
        while (work.Count > 0)
        {
            var t = work.Dequeue(); if (Has(t)) continue;
            if (t.BaseType != null) Type(t.BaseType);
            foreach (var i in t.Interfaces) Type(i);
            if (t.TypeKind is TypeKind.Interface || t.IsAbstract) foreach (var m in t.GetMembers().Where(m => m.IsAbstract && m is IMethodSymbol { AssociatedSymbol: null } or IPropertySymbol { IsAbstract: true })) used[t].Add(m);
            foreach (var m in used[t].ToList()) { if (m is IMethodSymbol mm) { Type(mm.ReturnType); foreach (var p in mm.Parameters) Type(p.Type); } if (m is IPropertySymbol pp) { Type(pp.Type); foreach (var p in pp.Parameters) Type(p.Type); } if (m is IFieldSymbol ff) Type(ff.Type); }
            if (t.TypeKind == TypeKind.Struct) foreach (var f in t.GetMembers().OfType<IFieldSymbol>().Where(f => !f.IsStatic)) if (f.DeclaredAccessibility == Accessibility.Public) { used[t].Add(f); Type(f.Type); }
        }
        var missing = used.Keys.Where(t => !Has(t)).OrderBy(t => t.ToDisplayString(), StringComparer.Ordinal).ToList();
        var miss = new HashSet<INamedTypeSymbol>(missing, SymbolEqualityComparer.Default);
        var order = new List<INamedTypeSymbol>(); var seen = new HashSet<INamedTypeSymbol>(SymbolEqualityComparer.Default);
        void Visit(INamedTypeSymbol t) { t = t?.OriginalDefinition; if (t == null || !miss.Contains(t) || !seen.Add(t)) return; Visit(t.BaseType); foreach (var i in t.Interfaces) Visit(i); foreach (var f in t.GetMembers().OfType<IFieldSymbol>()) if (!f.IsStatic && f.Type is INamedTypeSymbol { IsValueType: true } v) Visit(v); order.Add(t); }
        foreach (var t in missing) Visit(t);
        string Head(INamedTypeSymbol t) { var a = new List<string>(); for (var o = t; o != null; o = o.ContainingType) a.InsertRange(0, o.TypeParameters.Select(p => "class " + Names.TParam(p))); return a.Count > 0 ? "template <" + string.Join(", ", a) + "> " : ""; }
        string Pars(IEnumerable<IParameterSymbol> ps) => string.Join(", ", ps.Select((p, i) => Names.ParamType(p) + " a" + i));
        string Ns(INamedTypeSymbol t, string body) { var n = Names.NamespacePrefix(t.ContainingNamespace).Trim(':'); return n.Length > 0 ? "namespace " + n + " { " + body + " }\n" : body + "\n"; }
        var sb = new StringBuilder("#pragma once\n// Generated: empty shells of missing library types.\n");
        foreach (var t in order)
        {
            var n = Names.FlatName(t);
            if (t.TypeKind != TypeKind.Enum) { sb.Append(Ns(t, $"{Head(t)}struct {n};")); continue; }
            var u = Names.EnumUnderlying(t); var b = $"enum class {n} : {u} {{ " + string.Join(", ", t.GetMembers().OfType<IFieldSymbol>().Where(f => f.HasConstantValue).Select(f => Names.Escape(f.Name) + " = " + Names.Literal(f.ConstantValue, t.EnumUnderlyingType))) + " };";
            foreach (var op in "|&^") b += $" inline constexpr {n} operator{op}({n} a, {n} b) {{ return ({n})(({u})a {op} ({u})b); }}";
            b += $" ::System::String* __EnumToString({n}); ::System::Array1<{n}>* __EnumValues({n}*); ::System::Type* __EnumType({n}*);";
            sb.Append(Ns(t, b));
        }
        int members = 0;
        foreach (var t in order.Where(t => t.TypeKind != TypeKind.Enum))
        {
            bool st = t.TypeKind == TypeKind.Struct, ifc = t.TypeKind == TypeKind.Interface; var n = Names.FlatName(t); var b = new StringBuilder(); var bases = new List<string>();
            if (!st && !ifc) bases.Add("public " + (t.BaseType == null || t.BaseType.SpecialType == SpecialType.System_Object ? "::System::Object" : Names.TypeName(t.BaseType)));
            if (!st) foreach (var i in t.Interfaces) if (i.DeclaredAccessibility == Accessibility.Public) bases.Add("public virtual " + Names.TypeName(i));
            b.Append($"{Head(t)}struct {n}{(bases.Count > 0 ? " : " + string.Join(", ", bases) : "")} {{\n");
            if (st) b.Append($"  {n}() = default; bool Equals(const {n}& o) const; int32_t GetHashCode() const; ::System::String* ToString() const;\n"); else if (!ifc) b.Append("  ::System::Type* GetType() override; void __init();\n"); else b.Append($"  virtual ~{n}() = default;\n");
            b.Append("  static ::System::Type* __type();\n");
            foreach (var m in used[t])
            {
                members++;
                string V(ISymbol s) => s.IsStatic ? "static " : !st && (s.IsVirtual || s.IsAbstract || s.IsOverride || ifc) ? "virtual " : "";
                switch (m)
                {
                    case IMethodSymbol { MethodKind: MethodKind.Constructor } c: if (c.Parameters.Length > 0) b.Append(st ? $"  {n}({Pars(c.Parameters)});\n" : $"  void __init({Pars(c.Parameters)});\n"); break;
                    case IMethodSymbol mm when mm.MethodKind is MethodKind.Ordinary: if (st && mm.Name is "Equals" or "ToString" or "GetHashCode" && mm.Parameters.Length < 2) break; b.Append($"  {(mm.IsGenericMethod ? "template <" + string.Join(", ", mm.TypeParameters.Select(p => "class " + Names.TParam(p))) + "> " + (mm.IsStatic ? "static " : "") : V(mm))}{Names.ReturnType(mm)} {Names.MemberName(mm)}({Pars(mm.Parameters)});\n"); break;
                    case IMethodSymbol { MethodKind: MethodKind.UserDefinedOperator or MethodKind.Conversion } o: b.Append($"  static {Names.ReturnType(o)} {o.MetadataName}({Pars(o.Parameters)});\n"); break;
                    case IPropertySymbol p: var pn = p.IsIndexer ? "Item" : Names.MemberName(p); if (p.GetMethod != null) b.Append($"  {V(p)}{Names.TypeRef(p.Type)} get_{pn}({Pars(p.Parameters)});\n"); if (p.SetMethod != null) b.Append($"  {V(p)}void set_{pn}({Pars(p.Parameters)}{(p.Parameters.Length > 0 ? ", " : "")}{Names.TypeRef(p.Type)} value);\n"); break;
                    case IFieldSymbol f: b.Append($"  {(f.IsStatic ? "static " : "")}{Names.TypeRef(f.Type)} {Names.MemberName(f)};\n"); break;
                    case IEventSymbol e: b.Append($"  {(e.IsStatic ? "static " : "")}{Names.TypeRef(e.Type)} {Names.MemberName(e)};\n"); break;
                }
            }
            sb.Append(Ns(t, b.Append("};").ToString()));
        }
        File.WriteAllText(outFile, sb.ToString());
        File.WriteAllLines(outFile + ".missing.txt", order.Select(t => $"{used[t].Count}\t{t.TypeKind}\t{t.ToDisplayString()}"));
        Console.WriteLine($"external types used {used.Count}, already in the runtime {used.Count - missing.Count}, shells {missing.Count} with {members} members");
    }
}
