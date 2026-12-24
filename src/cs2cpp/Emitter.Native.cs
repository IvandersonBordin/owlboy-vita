using System.Text;
using Microsoft.CodeAnalysis;
using Microsoft.CodeAnalysis.CSharp.Syntax;
namespace Cs2Cpp;
// Interop and metadata the Zelda port did not need: P/Invoke, explicit layouts, boxed structs behind interfaces, interface events, reflection tables.
partial class Emitter
{
    static bool Explicit(INamedTypeSymbol t) => t.TypeKind == TypeKind.Struct && t.DeclaringSyntaxReferences.Any(r => ((TypeDeclarationSyntax)r.GetSyntax()).AttributeLists.ToString().Contains("LayoutKind.Explicit"));

    // Pack = 1 changes field offsets, so native libraries read the wrong fields without it.
    static bool Packed(INamedTypeSymbol t) => t.TypeKind == TypeKind.Struct && t.DeclaringSyntaxReferences.Any(r => ((TypeDeclarationSyntax)r.GetSyntax()).AttributeLists.ToString().Contains("Pack = 1"));

    // ---- P/Invoke: weak external declaration + wrapper with default marshalling.
    static string NativeName(IMethodSymbol m, DllImportData d) => $"__pi_{Names.FlatName(m.ContainingType)}_{m.Name}_{m.ContainingType.GetMembers(m.Name).IndexOf(m)}";
    static bool IsBool(ITypeSymbol t) => t.SpecialType == SpecialType.System_Boolean;
    static bool ByteBool(System.Collections.Immutable.ImmutableArray<AttributeData> a) => a.Any(x => x.AttributeClass?.Name == "MarshalAsAttribute" && x.ConstructorArguments.Length > 0 && Convert.ToInt32(x.ConstructorArguments[0].Value) is 3 or 4);
    static string NativeType(IParameterSymbol p)
    {
        if (p.RefKind is RefKind.Ref or RefKind.Out or RefKind.In) return (Names.IsRefType(p.Type) ? "void*" : Names.TypeRef(p.Type)) + "*";
        if (IsBool(p.Type)) return ByteBool(p.GetAttributes()) ? "uint8_t" : "int32_t";
        if (p.Type.SpecialType == SpecialType.System_String) return "const char*";
        if (p.Type is IArrayTypeSymbol a) return Names.IsRefType(a.ElementType) ? "void*" : Names.TypeRef(a.ElementType) + "*";
        return Names.IsRefType(p.Type) ? "void*" : Names.TypeRef(p.Type);
    }
    static string NativeArg(IParameterSymbol p)
    {
        var n = ParamName(p);
        if (p.RefKind is RefKind.Ref or RefKind.Out) return Names.IsRefType(p.Type) ? $"(void**)&{n}" : $"&{n}";
        if (p.RefKind == RefKind.In) return $"&{n}";
        if (p.Type.SpecialType == SpecialType.System_String) return $"{n} ? {n}->ToUtf8() : nullptr";
        if (p.Type is IArrayTypeSymbol a) return Names.IsRefType(a.ElementType) ? "nullptr" : $"{n} ? {n}->data : nullptr";
        if (p.Type.TypeKind == TypeKind.Delegate) return $"::rt::NativeFn({n})";
        return Names.IsRefType(p.Type) ? $"(void*){n}" : n;
    }
    static string NativeRet(IMethodSymbol m) => m.ReturnsVoid ? "void" : IsBool(m.ReturnType) ? (ByteBool(m.GetReturnTypeAttributes()) ? "uint8_t" : "int32_t") : m.ReturnType.SpecialType == SpecialType.System_String ? "const char*" : Names.TypeRef(m.ReturnType);
    static string PInvokeDecl(IMethodSymbol m, DllImportData d) =>
        $"extern {NativeRet(m)} {NativeName(m, d)}({string.Join(", ", m.Parameters.Select(NativeType))}) __asm__(\"{d.EntryPointName ?? m.Name}\") __attribute__((weak));\n";
    static string PInvoke(IMethodSymbol m, DllImportData d)
    {
        var fn = NativeName(m, d); var call = $"{fn}({string.Join(", ", m.Parameters.Select(NativeArg))})";
        var body = m.ReturnsVoid ? call : IsBool(m.ReturnType) ? $"return {call} != 0" : m.ReturnType.SpecialType == SpecialType.System_String ? $"return ::System::String::FromUtf8({call})" : $"return {call}";
        return $"{{ if (!{fn}) ::rt::MissingNative(\"{d.EntryPointName ?? m.Name}\"); {body}; }}";
    }

    // ---- type info extras
    string CreateFn(INamedTypeSymbol t, string full)
    {
        if (t.TypeKind == TypeKind.Struct) return $" t->create = []() -> ::System::Object* {{ return ::System::box({full}()); }};";
        if (t.IsAbstract || t.IsStatic || !t.InstanceConstructors.Any(c => c.Parameters.Length == 0)) return "";
        return $" t->create = []() -> ::System::Object* {{ return ::System::New<{full}>(); }};";
    }
    string Ifaces(INamedTypeSymbol t)
    {
        var l = t.AllInterfaces.Where(i => Names.IsSource(i, Comp) && !i.IsGenericType).ToList();
        return l.Count == 0 ? "" : $" t->interfaces = []() {{ return ::System::Array1<::System::Type*>::Of({{{string.Join(", ", l.Select(i => Names.TypeName(i) + "::__type()"))}}}); }};";
    }

    // ---- interface events: a virtual accessor returning the handler field
    IEnumerable<Stub> EventStubs(INamedTypeSymbol t)
    {
        foreach (var i in t.AllInterfaces)
        {
            if (t.BaseType != null && t.BaseType.AllInterfaces.Contains(i, SymbolEqualityComparer.Default)) continue;
            foreach (var e in i.GetMembers().OfType<IEventSymbol>())
                if (t.FindImplementationForInterfaceMember(e) is IEventSymbol impl)
                    yield return new Stub(t.IsAbstract && impl.IsAbstract ? "" : $"{Names.TypeRef(e.Type)}& __ev_{Names.MemberName(e)}() override {{ return this->{Names.MemberName(impl)}; }}", null);
        }
    }

    // ---- a boxed struct must be usable through the interfaces the struct implements
    void EmitBoxInterfaces(StringBuilder sb, INamedTypeSymbol t)
    {
        bool Keep(INamedTypeSymbol i) => Names.IsSource(i, Comp) || i.OriginalDefinition.ToDisplayString() is "System.Collections.Generic.IEnumerator<T>" or "System.IDisposable";
        var ifs = t.AllInterfaces.Where(Keep).ToList();
        if (ifs.Count == 0) return;
        var tn = Names.TypeName(t); var th = TemplateHeader(t); if (th == "") th = "template <> ";
        sb.Append($"namespace System {{ {th}struct BoxIfaces<{tn}> : BoxBase{string.Concat(ifs.Select(i => ", virtual " + Names.TypeName(i)))} {{\n    {tn} value;\n    void* __addr() override {{ return &value; }}\n");
        if (ifs.Any(i => i.OriginalDefinition.ToDisplayString() == "System.Collections.Generic.IEnumerator<T>")) ifs.AddRange(t.AllInterfaces.Where(i => i.ToDisplayString() == "System.Collections.IEnumerator"));
        foreach (var i in ifs)
            foreach (var m in i.GetMembers())
            {
                if (i.ToDisplayString() == "System.Collections.IEnumerator" && m.Name != "MoveNext") continue;
                if (t.FindImplementationForInterfaceMember(m) is not { } impl) continue;
                if (m is IMethodSymbol mm && IsOrdinaryMethod(mm) && !mm.IsGenericMethod && mm.Name != "Reset")
                    sb.Append($"    {Names.ReturnType(mm)} {Names.MemberName(mm)}({Params(mm)}) override {{ return value.{Names.MemberName(impl)}({string.Join(", ", mm.Parameters.Select(ParamName))}); }}\n");
                else if (m is IPropertySymbol p && !p.IsIndexer)
                {
                    var ip = (IPropertySymbol)impl; var n = Names.MemberName(p); var f = IsFieldLike(ip);
                    if (p.GetMethod != null) sb.Append($"    {Names.TypeRef(p.Type)} get_{n}() override {{ return value.{(f ? Names.MemberName(ip) : "get_" + Names.MemberName(ip) + "()")}; }}\n");
                    if (p.SetMethod != null) sb.Append($"    void set_{n}({Names.TypeRef(p.Type)} v) override {{ value.{(f ? Names.MemberName(ip) + " = v" : "set_" + Names.MemberName(ip) + "(v)")}; }}\n");
                }
            }
        sb.Append("}; }\n");
    }

    // ---- reflection tables
    bool FromGame(INamedTypeSymbol t) => t.DeclaringSyntaxReferences.Any(r => r.SyntaxTree.FilePath.Contains("/Owlboy/") || r.SyntaxTree.FilePath.Contains("/GamedevUtility/"));
    bool Reflects(INamedTypeSymbol t) => t.TypeKind == TypeKind.Class && !t.IsGenericType && (t.ContainingType == null || !t.ContainingType.IsGenericType) && (reflectTypes.Contains(t) || FromGame(t));
    string Constant(TypedConstant c)
    {
        if (c.Kind == TypedConstantKind.Type) return $"::System::TypeOf<{Names.TypeName((ITypeSymbol)c.Value)}>()";
        if (c.Kind == TypedConstantKind.Array) return $"{Names.TypeName(c.Type)}::Of({{{string.Join(", ", c.Values.Select(Constant))}}})";
        return Names.Literal(c.Value, c.Type);
    }
    string Attrs(ISymbol s)
    {
        var l = s.GetAttributes().Where(a => a.AttributeClass != null && Names.IsSource(a.AttributeClass, Comp) && FromGame(a.AttributeClass)).ToList();
        if (l.Count == 0) return "nullptr";
        var items = l.Select(a => $"({{ auto* a = ::System::New<{Names.TypeName(a.AttributeClass)}>({string.Join(", ", a.ConstructorArguments.Select(Constant))}); " + string.Concat(a.NamedArguments.Select(n =>
        {
            var m = a.AttributeClass.GetMembers(n.Key).First();
            return m is IPropertySymbol p && !IsFieldLike(p) ? $"a->set_{Names.MemberName(p)}({Constant(n.Value)}); " : $"a->{Names.MemberName(m)} = {Constant(n.Value)}; ";
        })) + "static_cast<::System::Object*>(a); })");
        return $"[]() {{ return ::System::Array1<::System::Object*>::Of({{{string.Join(", ", items)}}}); }}";
    }
    static string Unbox(ITypeSymbol t, string v) => Names.IsRefType(t) ? $"::System::cast<{Names.TypeName(t)}>({v})" : BodyWriter.IsNullable(t) ? $"::System::unboxNullable<{Names.TypeRef(((INamedTypeSymbol)t).TypeArguments[0])}>({v})" : $"::System::unbox<{Names.TypeRef(t)}>({v})";
    static bool Plain(ITypeSymbol t) => t is not IPointerTypeSymbol && !t.IsRefLikeType;
    string ReflectExtras(INamedTypeSymbol t, string full)
    {
        var sb = new StringBuilder(); var props = new List<string>(); var methods = new List<string>(); const string O = "::System::Object*";
        foreach (var p in t.GetMembers().OfType<IPropertySymbol>().Where(p => !p.IsIndexer && p.ExplicitInterfaceImplementations.Length == 0 && Plain(p.Type) && p.DeclaredAccessibility == Accessibility.Public))
        {
            var recv = p.IsStatic ? full + "::" : $"::System::cast<{full}>(o)->"; var n = Names.MemberName(p); var f = IsFieldLike(p);
            var get = p.GetMethod == null ? "nullptr" : $"[]({O} o) -> {O} {{ return ::System::box({recv}{(f ? n : $"get_{n}()")}); }}";
            var set = p.SetMethod is not { DeclaredAccessibility: Accessibility.Public } ? "nullptr" : $"[]({O} o, {O} v) {{ {recv}{(f ? $"{n} = {Unbox(p.Type, "v")}" : $"set_{n}({Unbox(p.Type, "v")})")}; }}";
            props.Add($"::System::Reflection::MakeProp(u\"{p.Name}\", ::System::TypeOf<{Names.TypeName(p.Type)}>(), {(p.IsStatic ? "true" : "false")}, {get}, {set}, {Attrs(p)})");
        }
        foreach (var m in t.GetMembers().OfType<IMethodSymbol>().Where(m => m.MethodKind == MethodKind.Ordinary && !m.IsGenericMethod && m.RefKind == RefKind.None && (m.DeclaredAccessibility == Accessibility.Public || Attrs(m) != "nullptr")
            && m.Parameters.All(p => p.RefKind == RefKind.None && Plain(p.Type)) && (m.ReturnsVoid || Plain(m.ReturnType)) && m.GetDllImportData() == null))
        {
            var ps = m.Parameters.Select(p => $"::System::Reflection::MakeParam(u\"{p.Name}\", ::System::TypeOf<{Names.TypeName(p.Type)}>(), {(p.HasExplicitDefaultValue ? "true" : "false")}, {(p.HasExplicitDefaultValue ? BoxLiteral(p) : "nullptr")})");
            var call = $"{(m.IsStatic ? full + "::" : $"::System::cast<{full}>(o)->")}{Names.MemberName(m)}({string.Join(", ", m.Parameters.Select((p, i) => Unbox(p.Type, $"a->at({i})")))})";
            methods.Add($"::System::Reflection::MakeMethod(u\"{m.Name}\", {(m.ReturnsVoid ? "nullptr" : $"::System::TypeOf<{Names.TypeName(m.ReturnType)}>()")}, {(m.IsStatic ? "true" : "false")}, {(m.DeclaredAccessibility == Accessibility.Public ? "true" : "false")}, {{{string.Join(", ", ps)}}}, []({O} o, ::System::Array1<{O}>* a) -> {O} {{ {(m.ReturnsVoid ? call + "; return nullptr" : $"return ::System::box({call})")}; }}, {Attrs(m)})");
        }
        if (props.Count > 0) sb.Append($"    t->props = ::System::Array1<::System::Reflection::PropertyInfo*>::Of({{{string.Join(",\n        ", props)}}});\n");
        if (methods.Count > 0) sb.Append($"    t->methods = ::System::Array1<::System::Reflection::MethodInfo*>::Of({{{string.Join(",\n        ", methods)}}});\n");
        return sb.ToString();
    }
    void EmitTypeRegistry()
    {
        var sb = new StringBuilder("// Generated by Cs2Cpp. Do not edit.\n#include \"types.h\"\nnamespace rt {\nextern const TypeEntry g_types[]; extern const int g_typeCount;\nconst TypeEntry g_types[] = {\n"); int n = 0;
        foreach (var t in ClassLike.Where(t => !t.IsGenericType && t.ContainingType is not { IsGenericType: true }).OrderBy(ReflectNames.Full, StringComparer.Ordinal)) { sb.Append($"    {{u\"{ReflectNames.Full(t)}\", &{Names.TypeName(t)}::__type}},\n"); n++; }
        foreach (var t in Types.Where(t => t.TypeKind == TypeKind.Enum && t.ContainingType is not { IsGenericType: true })) { sb.Append($"    {{u\"{ReflectNames.Full(t)}\", &::System::TypeOf<{Names.TypeName(t)}>}},\n"); n++; }
        File.WriteAllText(Path.Combine(outDir, "registry.cpp"), sb.Append($"}};\nconst int g_typeCount = {n};\n}}\n").ToString());
    }
}
