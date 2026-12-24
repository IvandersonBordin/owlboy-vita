#pragma once
// Library pieces Owlboy and FNA need beyond the Zelda port: interop, reflection registry, more collections.
#include "io.h"
extern "C" {
int GC_general_register_disappearing_link(void**, const void*);
void* GC_malloc_uncollectable(size_t);
void GC_free(void*);
}
namespace rt {
[[noreturn]] void MissingNative(const char* name);
void EnsureThread();  // registers a native callback thread with the collector
struct TypeEntry { const char16_t* name; System::Type* (*get)(); };
extern const TypeEntry g_types[];
extern const int g_typeCount;

// Delegates handed to native code: each signature owns a pool of C functions that forward to a delegate.
template <class Sig> struct NativeThunks;
template <class R, class... A>
struct NativeThunks<R(A...)> {
    static constexpr int N = 32;
    static inline System::Fn<R(A...)>* slots[N] = {};
    template <int I> static R call(A... a) { EnsureThread(); return slots[I]->Invoke(a...); }
    template <int... I> static constexpr void* at(int i, std::integer_sequence<int, I...>) { void* t[] = {(void*)&call<I>...}; return t[i]; }
    static void* get(System::Fn<R(A...)>* f) {
        if (!f) return nullptr;
        for (int i = 0; i < N; i++) {
            if (!slots[i]) slots[i] = f;
            if (slots[i] == f || (f->single && slots[i]->single && System::Delegate::Same<System::Fn<R(A...)>>(slots[i]->single, f->single))) return at(i, std::make_integer_sequence<int, N>());
        }
        MissingNative("too many native callbacks");
    }
};
template <class S> inline void* NativeFn(System::Fn<S>* f) { return NativeThunks<S>::get(f); }
}  // namespace rt

namespace System {
#define OWL_ENUM_STR(T) inline String* __EnumToString(T v) { return ToStr((int64_t)v); }
#define OWL_TYPE(N, FULL, BASE) static Type* __type() { static Type* t = Type::Create(u## #N, u"" FULL, BASE::__type()); return t; } Type* GetType() override { return __type(); }

struct Attribute : Object {
    static Object* GetCustomAttribute(Reflection::MemberInfo* m, Type* t) { auto* a = m->GetCustomAttributes(t, true); return a->length ? a->data[0] : nullptr; }
    static Object* GetCustomAttribute(Reflection::Assembly*, Type*) { return nullptr; }
    static Type* __type();
    Type* GetType() override { return __type(); }
};
struct Activator {
    static Object* CreateInstance(Type* t);
    static Object* CreateInstance(Type* t, Array1<Object*>* args);
    static Object* CreateInstance(Type* t, Array1<Object*>* args, Array1<Object*>*) { return CreateInstance(t, args); }
    static Object* CreateInstance(Type* t, Reflection::BindingFlags, Object*, Array1<Object*>* args, Object*) { return CreateInstance(t, args); }
    template <class T> static T CreateInstance() {
        if constexpr (std::is_pointer_v<T>) return New<std::remove_pointer_t<T>>(); else return T{};
    }
};
struct UnhandledExceptionEventArgs : EventArgs {
    Object* ex = nullptr;
    void __init(Object* e, bool) { ex = e; }
    Object* get_ExceptionObject() { return ex; }
};
struct AppDomain : Object {
    Fn<void(Object*, EventArgs*)>* ProcessExit = nullptr;
    Fn<void(Object*, UnhandledExceptionEventArgs*)>* UnhandledException = nullptr;
    void add_ProcessExit(Fn<void(Object*, EventArgs*)>* f) { ProcessExit = Delegate::Combine(ProcessExit, f); }
    void add_UnhandledException(Fn<void(Object*, UnhandledExceptionEventArgs*)>* f) { UnhandledException = Delegate::Combine(UnhandledException, f); }
    void remove_UnhandledException(Fn<void(Object*, UnhandledExceptionEventArgs*)>* f) { UnhandledException = Delegate::Remove(UnhandledException, f); }
    static AppDomain* get_CurrentDomain();
    String* get_FriendlyName() { return STR(u"Owlboy.exe"); }
    String* get_BaseDirectory() { return AppContext::get_BaseDirectory(); }
};
struct BitConverter {
    static constexpr bool IsLittleEndian = true;
    template <class T> static T at(Array1<uint8_t>* a, int32_t i) { if (i < 0 || i + (int32_t)sizeof(T) > a->length) ThrowArgument("BitConverter"); T v; std::memcpy(&v, a->data + i, sizeof v); return v; }
    static int32_t ToInt32(Array1<uint8_t>* a, int32_t i) { return at<int32_t>(a, i); }
    static int16_t ToInt16(Array1<uint8_t>* a, int32_t i) { return at<int16_t>(a, i); }
    static float ToSingle(Array1<uint8_t>* a, int32_t i) { return at<float>(a, i); }
};
struct GC {
    static void SuppressFinalize(Object*) {}
    static void ReRegisterForFinalize(Object*) {}
    static void Collect();
    static void WaitForPendingFinalizers() {}
};
struct WeakReference : Object {
    uintptr_t hidden = 0;  // inverted, so the collector does not see it; cleared when the target dies
    void __init(Object* o) { set_Target(o); }
    void __init(Object* o, bool) { set_Target(o); }
    void set_Target(Object* o) { hidden = o ? ~(uintptr_t)o : 0; if (o) GC_general_register_disappearing_link((void**)&hidden, o); }
    Object* get_Target() { return hidden ? (Object*)~hidden : nullptr; }
    bool get_IsAlive() { return hidden != 0; }
};
struct Version : Object, IComparableT<Version*>, IEquatable<Version*> {
    int32_t a = 0, b = 0, c = 0, d = 0;
    using Object::Equals;
    void __init(int32_t x, int32_t y) { a = x; b = y; }
    void __init(int32_t x, int32_t y, int32_t z, int32_t w) { a = x; b = y; c = z; d = w; }
    int32_t get_Major() { return a; }
    int32_t get_Minor() { return b; }
    int32_t get_Build() { return c; }
    int32_t get_Revision() { return d; }
    int32_t CompareTo(Version* o) override { int32_t x[] = {a - o->a, b - o->b, c - o->c, d - o->d}; for (int32_t v : x) if (v) return v; return 0; }
    bool Equals(Version* o) override { return o && CompareTo(o) == 0; }
    String* ToString() override { return String::Format(STR(u"{0}.{1}.{2}.{3}"), Array1<Object*>::Of({box(a), box(b), box(c), box(d)})); }
};
struct Uri : Object {
    String* s = nullptr;
    void __init(String* p) { s = p; }
    void __init(Uri*, String* p) { s = p; }
    bool get_IsAbsoluteUri() { return s->StartsWith(STR(u"file:")) || s->StartsWith(STR(u"/")); }
    bool get_IsFile() { return get_IsAbsoluteUri(); }
    String* get_LocalPath() { return s->StartsWith(STR(u"file://")) ? s->Substring(7) : s; }
    String* ToString() override { return s; }
};
enum class PlatformID : int32_t { Win32S = 0, Win32Windows = 1, Win32NT = 2, WinCE = 3, Unix = 4, Xbox = 5, MacOSX = 6 };
OWL_ENUM_STR(PlatformID)
struct OperatingSystem : Object {
    PlatformID get_Platform() { return PlatformID::Unix; }
};
template <class A, class B>
struct Tuple_2 : Object {
    A Item1{}; B Item2{};
    void __init(A a, B b) { Item1 = a; Item2 = b; }
    A get_Item1() { return Item1; }
    B get_Item2() { return Item2; }
    bool Equals(Object* o) override { auto* t = dynamic_cast<Tuple_2*>(o); return t && Eq<A>::eq(Item1, t->Item1) && Eq<B>::eq(Item2, t->Item2); }
    int32_t GetHashCode() override { return Eq<A>::hash(Item1) * 33 ^ Eq<B>::hash(Item2); }
};
template <class A, class B, class C>
struct Tuple_3 : Object {
    A Item1{}; B Item2{}; C Item3{};
    void __init(A a, B b, C c) { Item1 = a; Item2 = b; Item3 = c; }
    A get_Item1() { return Item1; }
    B get_Item2() { return Item2; }
    C get_Item3() { return Item3; }
    bool Equals(Object* o) override { auto* t = dynamic_cast<Tuple_3*>(o); return t && Eq<A>::eq(Item1, t->Item1) && Eq<B>::eq(Item2, t->Item2) && Eq<C>::eq(Item3, t->Item3); }
    int32_t GetHashCode() override { return (Eq<A>::hash(Item1) * 33 ^ Eq<B>::hash(Item2)) * 33 ^ Eq<C>::hash(Item3); }
};
namespace Runtime::ExceptionServices {
struct FirstChanceExceptionEventArgs : EventArgs { Exception* ex = nullptr; Exception* get_Exception() { return ex; } };
}
namespace Diagnostics {
struct Debugger { static bool get_IsAttached() { return false; } static void Break() {} };
struct Process : Object { static Process* Start(String*) { return nullptr; } };
}
namespace Globalization {
struct NumberFormatInfo : Object, IFormatProvider {
    static NumberFormatInfo* get_InvariantInfo() { return New<NumberFormatInfo>(); }
    String* get_CurrencyDecimalSeparator() { return STR(u"."); }
    void set_CurrencyDecimalSeparator(String*) {}
    void set_NumberDecimalSeparator(String*) {}
};
struct TextInfo : Object { String* get_ListSeparator() { return STR(u","); } };
inline NumberFormatInfo* CultureInfo::get_NumberFormat() { return New<NumberFormatInfo>(); }
inline TextInfo* CultureInfo::get_TextInfo() { return New<TextInfo>(); }
}  // namespace Globalization

// ---------------------------------------------------------------- interop
namespace Runtime::InteropServices {
using ExternalException = ::System::ExternalException;
enum class GCHandleType : int32_t { Weak = 0, WeakTrackResurrection = 1, Normal = 2, Pinned = 3 };
OWL_ENUM_STR(GCHandleType)
struct GCHandle {
    Object** cell = nullptr;  // uncollectable, keeps the target alive; objects never move
    static GCHandle Alloc(Object* o, GCHandleType = GCHandleType::Normal) { GCHandle h; h.cell = (Object**)GC_malloc_uncollectable(sizeof(Object*)); *h.cell = o; return h; }
    intptr_t AddrOfPinnedObject();
    Object* get_Target() { return *cell; }
    bool get_IsAllocated() { return cell; }
    void Free() { if (cell) GC_free(cell); cell = nullptr; }
    bool Equals(const GCHandle& o) const { return cell == o.cell; }
    int32_t GetHashCode() const { return (int32_t)(intptr_t)cell; }
};
struct Marshal {
    static intptr_t AllocHGlobal(int32_t n);
    static void FreeHGlobal(intptr_t p);
    static String* PtrToStringAnsi(intptr_t p) { return String::FromUtf8((const char*)p); }
    static intptr_t StringToHGlobalAuto(String* s);
    static intptr_t StringToHGlobalAnsi(String* s) { return StringToHGlobalAuto(s); }
    static int32_t SizeOf(Type* t);
    static Object* PtrToStructure(intptr_t p, Type* t);
    static void StructureToPtr(Object* o, intptr_t p, bool);
    static int32_t GetHRForException(Exception*) { return 0; }
    template <class S> static intptr_t GetFunctionPointerForDelegate(Fn<S>* f) { return (intptr_t)::rt::NativeFn(f); }
    static Object* GetDelegateForFunctionPointer(intptr_t, Type*) { ::rt::MissingNative("GetDelegateForFunctionPointer"); }
    template <class T> static void Copy(intptr_t src, Array1<T>* dst, int32_t at, int32_t n) { if (at < 0 || n < 0 || at + n > dst->length) ThrowArgument("Marshal.Copy"); std::memcpy(dst->data + at, (void*)src, n * sizeof(T)); }
    template <class T> static void Copy(Array1<T>* src, int32_t at, intptr_t dst, int32_t n) { if (at < 0 || n < 0 || at + n > src->length) ThrowArgument("Marshal.Copy"); std::memcpy((void*)dst, src->data + at, n * sizeof(T)); }
};
struct OSPlatform { int32_t id = 0; static OSPlatform get_Windows() { return {1}; } static OSPlatform get_Linux() { return {2}; } static OSPlatform get_OSX() { return {3}; } };
struct RuntimeInformation { static bool IsOSPlatform(OSPlatform p) { return p.id == 2; } };
}  // namespace Runtime::InteropServices

// ---------------------------------------------------------------- collections
namespace Collections {
struct IList { virtual ~IList() = default; };
struct ICollection { virtual ~ICollection() = default; };
struct IDictionary { virtual ~IDictionary() = default; virtual Object* get_Item(Object* key) = 0; };
struct BitArray : Object {
    Array1<bool>* a = nullptr;
    void __init(int32_t n) { a = Array1<bool>::New(n); }
    bool get_Item(int32_t i) { return a->at(i); }
    void set_Item(int32_t i, bool v) { a->at(i) = v; }
    bool Get(int32_t i) { return a->at(i); }
    void Set(int32_t i, bool v) { a->at(i) = v; }
    int32_t get_Length() { return a->length; }
};
namespace Generic {
using KeyNotFoundException = ::System::KeyNotFoundException;
template <class T>
struct Comparer : Object, virtual IComparer<T> {
    struct Def;
    static Comparer* get_Default();
    static Comparer* Create(Fn<int32_t(T, T)>* f);
};
template <class T>
struct Comparer<T>::Def final : Comparer<T> {
    Fn<int32_t(T, T)>* f = nullptr;
    int32_t Compare(T a, T b) override { return f ? f->Invoke(a, b) : Cmp<T>::cmp(a, b); }
};
template <class T> Comparer<T>* Comparer<T>::get_Default() { static Comparer* c = new Def(); return c; }
template <class T> Comparer<T>* Comparer<T>::Create(Fn<int32_t(T, T)>* f) { auto* c = new Def(); c->f = f; return c; }
template <class T>
struct EqualityComparer : Object, virtual IEqualityComparer<T> {
    using Object::Equals;
    using Object::GetHashCode;
    struct Def;
    static EqualityComparer* get_Default();
    bool Equals(T a, T b) override = 0;
    int32_t GetHashCode(T a) override = 0;
};
template <class T>
struct EqualityComparer<T>::Def final : EqualityComparer<T> {
    bool Equals(T a, T b) override { return Eq<T>::eq(a, b); }
    int32_t GetHashCode(T a) override { return Eq<T>::hash(a); }
};
template <class T> EqualityComparer<T>* EqualityComparer<T>::get_Default() { static EqualityComparer* c = new Def(); return c; }

// Enumerator structs of the library collections wrap the interface enumerator.
template <class T>
struct EnumWrap {
    IEnumerator<T>* e = nullptr;
    EnumWrap() = default;
    EnumWrap(IEnumerator<T>* p) : e(p) {}
    operator IEnumerator<T>*() const { return e; }
    explicit operator IEnumerator<Object*>*() const requires(!std::is_same_v<T, Object*>) { auto* b = new BoxingEnumerator<T>(); b->inner = e; return b; }
    bool MoveNext() { return e->MoveNext(); }
    T get_Current() { return e->get_Current(); }
    void Dispose() {}
};
template <class T> struct List__Enumerator : EnumWrap<T> { using EnumWrap<T>::EnumWrap; };
template <class T> struct Queue__Enumerator : EnumWrap<T> { using EnumWrap<T>::EnumWrap; };
template <class K, class V> struct Dictionary__Enumerator : EnumWrap<KeyValuePair<K, V>> { using EnumWrap<KeyValuePair<K, V>>::EnumWrap; };

template <class T>
struct LinkedListNode : Object {
    T value{};
    LinkedListNode *prev = nullptr, *next = nullptr;
    T get_Value() { return value; }
    void set_Value(T v) { value = v; }
    LinkedListNode* get_Previous() { return prev; }
    LinkedListNode* get_Next() { return next; }
};
template <class T>
struct LinkedList : Object, virtual IReadOnlyCollection<T>, virtual ICollection<T> {
    using Node = LinkedListNode<T>;
    Node *first = nullptr, *last = nullptr;
    int32_t count = 0;
    void __init() {}
    Node* get_First() { return first; }
    Node* get_Last() { return last; }
    int32_t get_Count() override { return count; }
    Node* AddFirst(T v) { auto* n = new Node(); n->value = v; n->next = first; (first ? first->prev : last) = n; first = n; count++; return n; }
    Node* AddLast(T v) { auto* n = new Node(); n->value = v; n->prev = last; (last ? last->next : first) = n; last = n; count++; return n; }
    void Add(T v) override { AddLast(v); }
    void Remove(Node* n) { (n->prev ? n->prev->next : first) = n->next; (n->next ? n->next->prev : last) = n->prev; n->next = n->prev = nullptr; count--; }
    bool Remove(T v) override { for (auto* n = first; n; n = n->next) if (Eq<T>::eq(n->value, v)) { Remove(n); return true; } return false; }
    void RemoveFirst() { if (!first) ThrowInvalidOperation("The LinkedList is empty."); Remove(first); }
    void RemoveLast() { if (!last) ThrowInvalidOperation("The LinkedList is empty."); Remove(last); }
    void Clear() override { first = last = nullptr; count = 0; }
    struct It { Node* n = nullptr; T operator*() const { return n->value; } It& operator++() { n = n->next; return *this; } bool operator!=(const It& o) const { return n != o.n; } };
    It begin() { return {first}; }
    It end() { return {nullptr}; }
    IEnumerator<T>* GetEnumerator() override { auto* e = new RangeEnumerator<T, LinkedList>(); e->owner = this; e->it = begin(); e->e = end(); return e; }
};
template <class K, class V>
struct SortedList : Object, virtual IReadOnlyCollection<KeyValuePair<K, V>>, virtual IDictionary<K, V> {
    List<K>* keys = nullptr;
    List<V>* values = nullptr;
    IComparer<K>* comparer = nullptr;
    void __init() { keys = New<List<K>>(); values = New<List<V>>(); }
    void __init(int32_t) { __init(); }
    void __init(IComparer<K>* c) { __init(); comparer = c; }
    int32_t find(const K& k) {
        int32_t lo = 0, hi = keys->size - 1;
        while (lo <= hi) {
            int32_t m = (lo + hi) / 2, c = comparer ? comparer->Compare(keys->items->data[m], k) : Cmp<K>::cmp(keys->items->data[m], k);
            if (!c) return m;
            if (c < 0) lo = m + 1; else hi = m - 1;
        }
        return ~lo;
    }
    int32_t get_Count() override { return keys->size; }
    V get_Item(K k) override { int32_t i = find(k); if (i < 0) ThrowKeyNotFound(); return values->items->data[i]; }
    void set_Item(K k, V v) override { int32_t i = find(k); if (i >= 0) values->items->data[i] = v; else { keys->Insert(~i, k); values->Insert(~i, v); } }
    bool ContainsKey(K k) override { return find(k) >= 0; }
    bool ContainsValue(V v) { return values->Contains(v); }
    bool TryGetValue(K k, V& v) override { int32_t i = find(k); v = i >= 0 ? values->items->data[i] : V{}; return i >= 0; }
    void Add(K k, V v) override { int32_t i = find(k); if (i >= 0) ThrowArgument("An entry with the same key already exists."); keys->Insert(~i, k); values->Insert(~i, v); }
    bool Remove(K k) override { int32_t i = find(k); if (i < 0) return false; RemoveAt(i); return true; }
    void RemoveAt(int32_t i) { keys->RemoveAt(i); values->RemoveAt(i); }
    void Clear() override { keys->Clear(); values->Clear(); }
    int32_t IndexOfKey(K k) { int32_t i = find(k); return i < 0 ? -1 : i; }
    int32_t IndexOfValue(V v) { return values->IndexOf(v); }
    List<K>* get_Keys() override { return keys; }
    List<V>* get_Values() override { return values; }
    struct It { SortedList* l = nullptr; int32_t i = 0; KeyValuePair<K, V> operator*() const { return {l->keys->items->data[i], l->values->items->data[i]}; } It& operator++() { i++; return *this; } bool operator!=(const It& o) const { return i != o.i; } };
    It begin() { return {this, 0}; }
    It end() { return {this, keys->size}; }
    IEnumerator<KeyValuePair<K, V>>* GetEnumerator() override { auto* e = new RangeEnumerator<KeyValuePair<K, V>, SortedList>(); e->owner = this; e->it = begin(); e->e = end(); return e; }
};
}  // namespace Generic
namespace Concurrent {
template <class K, class V> struct ConcurrentDictionary : Generic::Dictionary<K, V> {};
}
namespace ObjectModel {}
}  // namespace Collections

// ---------------------------------------------------------------- others
namespace Reflection {
struct AssemblyName : Object {
    String* get_Name() { return STR(u"Owlboy"); }
    Version* get_Version() { return New<Version>(1, 3, 0, 0); }
};
using TargetInvocationException = ::System::TargetInvocationException;
struct AssemblyTitleAttribute : Attribute { String* get_Title() { return STR(u"Owlboy"); } };
}
namespace Security::Cryptography {
struct MD5 : Object, IDisposable {
    static MD5* Create() { return New<MD5>(); }
    Array1<uint8_t>* ComputeHash(Array1<uint8_t>* a) { return ComputeHash(a, 0, a->length); }
    Array1<uint8_t>* ComputeHash(Array1<uint8_t>* a, int32_t at, int32_t n);
    Array1<uint8_t>* ComputeHash(IO::Stream* s) { return ComputeHash(s->ReadAllRemaining()); }
    void Dispose() override {}
};
}  // namespace Security::Cryptography
namespace IO {
struct DriveInfo : Object {
    void __init(String*) {}
    bool get_IsReady() { return true; }
    int64_t get_AvailableFreeSpace() { return 1ll << 34; }
    int64_t get_TotalSize() { return 1ll << 36; }
};
}  // namespace IO
namespace Threading {
struct WaitHandle : Object, IDisposable { void Dispose() override {} };
struct EventWaitHandle : WaitHandle { bool Set() { return true; } };
struct ManualResetEvent : EventWaitHandle { void __init(bool) {} };
namespace Tasks {
struct ParallelLoopResult {};
struct ParallelOptions : Object { int32_t n = -1; int32_t get_MaxDegreeOfParallelism() { return n; } void set_MaxDegreeOfParallelism(int32_t v) { n = v; } };
struct Parallel {
    static ParallelLoopResult For(int32_t a, int32_t b, Fn<void(int32_t)>* f) { for (; a < b; a++) f->Invoke(a); return {}; }
    static ParallelLoopResult For(int32_t a, int32_t b, ParallelOptions*, Fn<void(int32_t)>* f) { return For(a, b, f); }
};
}  // namespace Tasks
}  // namespace Threading
namespace Linq {
template <class T> using ParallelQuery_1 = IEnumerable<T>;
struct ParallelEnumerable {
    template <class T> static IEnumerable<T>* AsParallel(IEnumerable<T>* s) { return s; }
    template <class T> static bool Any(IEnumerable<T>* s, Fn<bool(T)>* f) { return Enumerable::Any(s, f); }
    template <class T, class A> static A Aggregate(IEnumerable<T>* s, A a, Fn<A(A, T)>* f) { for (auto v : Each(s)) a = f->Invoke(a, v); return a; }
};
}  // namespace Linq
struct IServiceProvider { virtual ~IServiceProvider() = default; virtual Object* GetService(Type* t) = 0; };
struct ICloneable { virtual ~ICloneable() = default; virtual Object* Clone() = 0; };
}  // namespace System

namespace K4os::Compression::LZ4 {
enum class LZ4Level : int32_t { L00_FAST = 0, L03_HC = 3, L04_HC = 4, L05_HC = 5, L06_HC = 6, L07_HC = 7, L08_HC = 8, L09_HC = 9, L10_OPT = 10, L11_OPT = 11, L12_MAX = 12 };
inline ::System::String* __EnumToString(LZ4Level v) { return ::System::ToStr((int32_t)v); }
struct LZ4Pickler {
    static ::System::Array1<uint8_t>* Unpickle(::System::Array1<uint8_t>* a) { return Unpickle(a, 0, a->length); }
    static ::System::Array1<uint8_t>* Unpickle(::System::Array1<uint8_t>* a, int32_t at, int32_t n);
    static ::System::Array1<uint8_t>* Pickle(uint8_t* p, int32_t n, LZ4Level = LZ4Level::L00_FAST);  // stored, not compressed
    static ::System::Array1<uint8_t>* Pickle(::System::Array1<uint8_t>* a, LZ4Level l = LZ4Level::L00_FAST) { return Pickle(a->data, a->length, l); }
};
}  // namespace K4os::Compression::LZ4

namespace System {
// foreach over a source type whose GetEnumerator returns a struct.
template <class E>
struct StructRange {
    E e;
    struct It { E* e; bool done; auto operator*() const { return e->get_Current(); } It& operator++() { done = !e->MoveNext(); return *this; } bool operator!=(const It& o) const { return done != o.done; } };
    It begin() { return {&e, !e.MoveNext()}; }
    It end() { return {&e, true}; }
};
template <class C>
    requires requires(C* c) { c->GetEnumerator__s(); }
inline auto Each(C* c) { return StructRange<decltype(c->GetEnumerator__s())>{nn(c)->GetEnumerator__s()}; }
}  // namespace System
