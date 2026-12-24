using System;
using System.Collections.Generic;
using System.Linq;
using Microsoft.CodeAnalysis;
using Microsoft.CodeAnalysis.CSharp;
using Microsoft.CodeAnalysis.CSharp.Syntax;

namespace Cs2Cpp;

// Explicit null checks on member access (CS2CPP_NULL_CHECKS=1, off by default). On the PC a null dereference becomes a
// NullReferenceException through a SIGSEGV handler (src/port/main.cpp); on the Vita it is a data abort that ends the game, so the
// game's own catch blocks (MainGameFrame, GuiScreen, MenuScreen: the error panel) never run. With the switch the receiver of a field,
// property, event, indexer, array element, instance call or delegate call goes through ::System::__nn (types.h), which throws the
// managed exception. Without the switch nothing changes in the output.
partial class BodyWriter
{
    public static readonly bool NullChecks = Environment.GetEnvironmentVariable("CS2CPP_NULL_CHECKS") == "1";

    // `code` is the translation of receiver `e`; `t` its type (defaults to the type of `e`).
    string NN(string code, ExpressionSyntax e, ITypeSymbol t = null)
    {
        if (!NullChecks || e == null) return code;
        t ??= model.GetTypeInfo(e).Type;
        if (t == null || t is IPointerTypeSymbol || t.TypeKind == TypeKind.Dynamic) return code;
        if (!Names.IsRefType(t) && !Names.IsTypeParamRef(t)) return code;
        if (code == "this" || NeverNull(e)) return code;
        return $"::System::__nn({code})";
    }

    // Conservative: only expressions that cannot be null in C#.
    bool NeverNull(ExpressionSyntax e, int depth = 0)
    {
        while (e is ParenthesizedExpressionSyntax p) e = p.Expression;
        switch (e)
        {
            case ThisExpressionSyntax or BaseExpressionSyntax:
            case ObjectCreationExpressionSyntax or ImplicitObjectCreationExpressionSyntax or AnonymousObjectCreationExpressionSyntax:
            case ArrayCreationExpressionSyntax or ImplicitArrayCreationExpressionSyntax or StackAllocArrayCreationExpressionSyntax:
            case InterpolatedStringExpressionSyntax or TypeOfExpressionSyntax:
                return true;
            case LiteralExpressionSyntax l:
                return l.IsKind(SyntaxKind.StringLiteralExpression);
        }
        var cv = model.GetConstantValue(e);
        if (cv.HasValue) return cv.Value != null;
        if (depth < 4 && e is IdentifierNameSyntax id && model.GetSymbolInfo(id).Symbol is ILocalSymbol loc) return SingleAssignedNonNull(loc, depth);
        return false;
    }

    readonly Dictionary<ILocalSymbol, bool> neverNullLocals = new(SymbolEqualityComparer.Default);

    // A plain local whose only assignment is its initializer, and that initializer is never null.
    bool SingleAssignedNonNull(ILocalSymbol loc, int depth)
    {
        if (neverNullLocals.TryGetValue(loc, out var known)) return known;
        neverNullLocals[loc] = false;  // a cycle through the initializer counts as "may be null"
        bool ok = false;
        if (loc.RefKind == RefKind.None && !loc.IsConst && loc.DeclaringSyntaxReferences.Length == 1
            && loc.DeclaringSyntaxReferences[0].GetSyntax() is VariableDeclaratorSyntax { Initializer.Value: { } init } decl
            && decl.Parent is VariableDeclarationSyntax { Parent: LocalDeclarationStatementSyntax { UsingKeyword.RawKind: 0 } }
            && decl.SyntaxTree == model.SyntaxTree && NeverNull(init, depth + 1))
        {
            // The whole member (lambdas and local functions included) is searched for any other write.
            SyntaxNode scope = decl.Ancestors().LastOrDefault(a => a is MemberDeclarationSyntax or AccessorDeclarationSyntax) ?? decl.SyntaxTree.GetRoot();
            ok = !scope.DescendantNodes().OfType<IdentifierNameSyntax>()
                .Where(i => i.Identifier.ValueText == loc.Name && SymbolEqualityComparer.Default.Equals(model.GetSymbolInfo(i).Symbol, loc))
                .Any(Written);
        }
        return neverNullLocals[loc] = ok;
    }

    static bool Written(IdentifierNameSyntax id)
    {
        SyntaxNode n = id;
        while (n.Parent is ParenthesizedExpressionSyntax) n = n.Parent;
        switch (n.Parent)
        {
            case AssignmentExpressionSyntax a when a.Left == n: return true;
            case ArgumentSyntax arg when !arg.RefKindKeyword.IsKind(SyntaxKind.None): return true;
            case ArgumentSyntax { Parent: TupleExpressionSyntax }: return true;  // (x, y) = ... deconstruction
            case RefExpressionSyntax: return true;
            case PrefixUnaryExpressionSyntax or PostfixUnaryExpressionSyntax: return true;
        }
        return false;
    }
}
