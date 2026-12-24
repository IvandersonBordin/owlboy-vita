#pragma once
#include "collections.h"

namespace System::Linq {
using namespace ::System::Collections::Generic;
template <class T>
using IOrderedEnumerable = IEnumerable<T>;

// Where, Select and OfType run while the result is walked, as in C#: the game keeps some of these queries and walks them again after the source changed.
// The other operators still build a list at once.
template <class A, class B, class Step>
struct QueryEnumerator final : Object, IEnumerator<B> {
    IEnumerator<A>* in = nullptr;
    Step step;
    B cur{};
    bool MoveNext() override {
        while (in->MoveNext())
            if (step(in->get_Current(), cur)) return true;
        cur = B{};
        return false;
    }
    B get_Current() override { return cur; }
    void Dispose() override { in->Dispose(); }
};
template <class A, class B, class Step>
struct Query final : Object, virtual IEnumerable<B> {
    IEnumerable<A>* src = nullptr;
    Step step;
    IEnumerator<B>* GetEnumerator() override {
        auto* e = new QueryEnumerator<A, B, Step>();
        e->in = src->GetEnumerator();
        e->step = step;
        return e;
    }
    static IEnumerable<B>* Of(IEnumerable<A>* src, Step step) { auto* q = new Query(); q->src = nn(src); q->step = step; return q; }
};
template <class T>
struct WhereStep { Fn<bool(T)>* f = nullptr; bool operator()(T v, T& r) { if (!f->Invoke(v)) return false; r = v; return true; } };
template <class A, class B>
struct SelectStep { Fn<B(A)>* f = nullptr; bool operator()(A v, B& r) { r = f->Invoke(v); return true; } };
template <class A, class B>
struct SelectIndexStep { Fn<B(A, int32_t)>* f = nullptr; int32_t i = 0; bool operator()(A v, B& r) { r = f->Invoke(v, i++); return true; } };
template <class T, class R>
struct OfTypeStep { bool operator()(T v, R& r) { return (r = as<std::remove_pointer_t<R>>(v)) != nullptr; } };

struct Enumerable {
    template <class T>
    static List<T>* ToList(IEnumerable<T>* src) {
        auto* l = New<List<T>>();
        l->AddRange(nn(src));
        return l;
    }
    template <class T>
    static Array1<T>* ToArray(IEnumerable<T>* src) { return ToList(src)->ToArray(); }
    template <class A, class B>
    static IEnumerable<B>* Select(IEnumerable<A>* src, Fn<B(A)>* f) { return Query<A, B, SelectStep<A, B>>::Of(src, {f}); }
    template <class A, class B>
    static IEnumerable<B>* Select(IEnumerable<A>* src, Fn<B(A, int32_t)>* f) { return Query<A, B, SelectIndexStep<A, B>>::Of(src, {f}); }
    template <class A, class B>
    static IEnumerable<B>* SelectMany(IEnumerable<A>* src, Fn<IEnumerable<B>*(A)>* f) {
        auto* l = New<List<B>>();
        for (auto v : Each(nn(src))) l->AddRange(f->Invoke(v));
        return l;
    }
    template <class T>
    static IEnumerable<T>* Where(IEnumerable<T>* src, Fn<bool(T)>* f) { return Query<T, T, WhereStep<T>>::Of(src, {f}); }
    template <class T>
    static IEnumerable<T>* Concat(IEnumerable<T>* a, IEnumerable<T>* b) {
        auto* l = New<List<T>>();
        l->AddRange(nn(a));
        l->AddRange(nn(b));
        return l;
    }
    template <class R>
    static IEnumerable<R>* OfType(::System::Collections::IEnumerable* src) {
        auto* l = New<List<R>>();
        for (auto v : Each(nn(src)))
            if constexpr (std::is_pointer_v<R>) { if (auto* r = as<std::remove_pointer_t<R>>(v)) l->Add(r); }
            else if (isBoxed<R>(v)) l->Add(unbox<R>(v));
        return l;
    }
    template <class R>
    static IEnumerable<R>* Cast(::System::Collections::IEnumerable* src) {
        auto* l = New<List<R>>();
        for (auto v : Each(nn(src)))
            if constexpr (std::is_pointer_v<R>) l->Add(cast<std::remove_pointer_t<R>>(v));
            else l->Add(unbox<R>(v));
        return l;
    }
    template <class R, class T>
    static IEnumerable<R>* OfType(IEnumerable<T>* src) { return Query<T, R, OfTypeStep<T, R>>::Of(src, {}); }
    template <class R, class T>
    static IEnumerable<R>* Cast(IEnumerable<T>* src) {
        auto* l = New<List<R>>();
        for (auto v : Each(nn(src))) l->Add(cast<std::remove_pointer_t<R>>(v));
        return l;
    }
    template <class T, class K>
    static IOrderedEnumerable<T>* OrderBy(IEnumerable<T>* src, Fn<K(T)>* key, IComparer<K>* cmp = nullptr) {
        auto* l = ToList(src);
        std::stable_sort(l->begin(), l->end(), [&](const T& a, const T& b) {
            K ka = key->Invoke(a), kb = key->Invoke(b);
            return (cmp ? cmp->Compare(ka, kb) : Cmp<K>::cmp(ka, kb)) < 0;
        });
        return l;
    }
    template <class T, class K>
    static IOrderedEnumerable<T>* OrderByDescending(IEnumerable<T>* src, Fn<K(T)>* key, IComparer<K>* cmp = nullptr) {
        auto* l = ToList(src);
        std::stable_sort(l->begin(), l->end(), [&](const T& a, const T& b) {
            K ka = key->Invoke(a), kb = key->Invoke(b);
            return (cmp ? cmp->Compare(ka, kb) : Cmp<K>::cmp(ka, kb)) > 0;
        });
        return l;
    }
    template <class T>
    static T FirstOrDefault(IEnumerable<T>* src) {
        for (auto v : Each(nn(src))) return v;
        return T{};
    }
    template <class T>
    static T FirstOrDefault(IEnumerable<T>* src, Fn<bool(T)>* f) {
        for (auto v : Each(nn(src)))
            if (f->Invoke(v)) return v;
        return T{};
    }
    template <class T>
    static T First(IEnumerable<T>* src) {
        for (auto v : Each(nn(src))) return v;
        ThrowInvalidOperation("Sequence contains no elements");
    }
    template <class T>
    static T First(IEnumerable<T>* src, Fn<bool(T)>* f) {
        for (auto v : Each(nn(src)))
            if (f->Invoke(v)) return v;
        ThrowInvalidOperation("Sequence contains no matching element");
    }
    template <class T>
    static T Last(IEnumerable<T>* src) {
        auto* l = ToList(src);
        if (!l->size) ThrowInvalidOperation("Sequence contains no elements");
        return l->items->data[l->size - 1];
    }
    template <class T>
    static T LastOrDefault(IEnumerable<T>* src) {
        auto* l = ToList(src);
        return l->size ? l->items->data[l->size - 1] : T{};
    }
    template <class T>
    static bool Contains(IEnumerable<T>* src, T v) {
        for (auto x : Each(nn(src)))
            if (Eq<T>::eq(x, v)) return true;
        return false;
    }
    template <class T>
    static bool Any(IEnumerable<T>* src) {
        for (auto v : Each(nn(src))) { (void)v; return true; }
        return false;
    }
    template <class T>
    static bool Any(IEnumerable<T>* src, Fn<bool(T)>* f) {
        for (auto v : Each(nn(src)))
            if (f->Invoke(v)) return true;
        return false;
    }
    template <class T>
    static bool All(IEnumerable<T>* src, Fn<bool(T)>* f) {
        for (auto v : Each(nn(src)))
            if (!f->Invoke(v)) return false;
        return true;
    }
    template <class T>
    static int32_t Count(IEnumerable<T>* src) {
        if (auto* c = dynamic_cast<IReadOnlyCollection<T>*>(src)) return c->get_Count();
        int32_t n = 0;
        for (auto v : Each(nn(src))) { (void)v; n++; }
        return n;
    }
    template <class T>
    static int32_t Count(IEnumerable<T>* src, Fn<bool(T)>* f) {
        int32_t n = 0;
        for (auto v : Each(nn(src)))
            if (f->Invoke(v)) n++;
        return n;
    }
    template <class T, class K>
    static Dictionary<K, T>* ToDictionary(IEnumerable<T>* src, Fn<K(T)>* k) { auto* d = New<Dictionary<K, T>>(); for (auto v : Each(nn(src))) d->Add(k->Invoke(v), v); return d; }
    template <class T, class K, class V>
    static Dictionary<K, V>* ToDictionary(IEnumerable<T>* src, Fn<K(T)>* k, Fn<V(T)>* f) { auto* d = New<Dictionary<K, V>>(); for (auto v : Each(nn(src))) d->Add(k->Invoke(v), f->Invoke(v)); return d; }
    template <class T, class A>
    static A Aggregate(IEnumerable<T>* src, A a, Fn<A(A, T)>* f) { for (auto v : Each(nn(src))) a = f->Invoke(a, v); return a; }
    template <class T>
    static T Aggregate(IEnumerable<T>* src, Fn<T(T, T)>* f) { T a{}; bool any = false; for (auto v : Each(nn(src))) { a = any ? f->Invoke(a, v) : v; any = true; } if (!any) ThrowInvalidOperation("Sequence contains no elements"); return a; }
    static double Average(IEnumerable<double>* src) {
        double s = 0;
        int32_t n = 0;
        for (auto v : Each(nn(src))) { s += v; n++; }
        if (!n) ThrowInvalidOperation("Sequence contains no elements");
        return s / n;
    }
    template <class T>
    static T Sum(IEnumerable<T>* src) {
        T s{};
        for (auto v : Each(nn(src))) s += v;
        return s;
    }
    template <class T>
    static T Max(IEnumerable<T>* src) {
        bool any = false;
        T m{};
        for (auto v : Each(nn(src)))
            if (!any || v > m) { m = v; any = true; }
        return m;
    }
    template <class T>
    static T Min(IEnumerable<T>* src) {
        bool any = false;
        T m{};
        for (auto v : Each(nn(src)))
            if (!any || v < m) { m = v; any = true; }
        return m;
    }
    template <class T, class R>
    static R Max(IEnumerable<T>* src, Fn<R(T)>* f) { return Max(Select(src, f)); }
    template <class T, class R>
    static R Min(IEnumerable<T>* src, Fn<R(T)>* f) { return Min(Select(src, f)); }
    template <class T, class R>
    static R Sum(IEnumerable<T>* src, Fn<R(T)>* f) { return Sum(Select(src, f)); }
    template <class T>
    static IEnumerable<T>* Distinct(IEnumerable<T>* src) {
        auto* seen = New<HashSet<T>>();
        auto* l = New<List<T>>();
        for (auto v : Each(nn(src)))
            if (seen->Add(v)) l->Add(v);
        return l;
    }
    template <class T>
    static IEnumerable<T>* Reverse(IEnumerable<T>* src) {
        auto* l = ToList(src);
        l->Reverse();
        return l;
    }
    template <class T>
    static IEnumerable<T>* Skip(IEnumerable<T>* src, int32_t n) {
        auto* l = New<List<T>>();
        int32_t i = 0;
        for (auto v : Each(nn(src)))
            if (i++ >= n) l->Add(v);
        return l;
    }
    template <class T>
    static IEnumerable<T>* Take(IEnumerable<T>* src, int32_t n) {
        auto* l = New<List<T>>();
        int32_t i = 0;
        for (auto v : Each(nn(src))) {
            if (i++ >= n) break;
            l->Add(v);
        }
        return l;
    }
    template <class T>
    static T ElementAt(IEnumerable<T>* src, int32_t idx) { return ToList(src)->get_Item(idx); }
    static IEnumerable<int32_t>* Range(int32_t start, int32_t count) {
        auto* l = New<List<int32_t>>();
        for (int32_t i = 0; i < count; i++) l->Add(start + i);
        return l;
    }
    template <class T>
    static IEnumerable<T>* Empty() { return New<List<T>>(); }
};

}  // namespace System::Linq
