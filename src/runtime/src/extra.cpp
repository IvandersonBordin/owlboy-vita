// Implementations for rt/extra.h and the reflection, regex and enum additions.
#include "rt/extra.h"
#include "rt/lz4.h"
#include <algorithm>
#include <climits>
#include <cstdio>
#include <cstdlib>
#include <regex>
#include <string>
#include <unistd.h>
#include <unordered_map>

extern "C" {
void rt_log(const char*);
#if OWL_THREADS
struct GC_stack_base { void* mem_base; void* pad; };
int GC_get_stack_base(GC_stack_base*);
int GC_register_my_thread(const GC_stack_base*);
int GC_unregister_my_thread(void);
int GC_thread_is_registered(void);
#endif
}
namespace rt {
void MissingNative(const char* name) {
    std::string m = std::string("missing native function: ") + name;
    rt_log(m.c_str());
    throw System::NewEx<System::DllNotFoundException>(System::String::FromUtf8(m.c_str()));
}
void EnsureThread() {
#if OWL_THREADS
    struct Guard { bool mine = false; ~Guard() { if (mine) GC_unregister_my_thread(); } };
    static thread_local Guard g;
    if (g.mine || GC_thread_is_registered()) return;
    GC_stack_base b;
    if (GC_get_stack_base(&b) == 0) { GC_register_my_thread(&b); g.mine = true; }
#endif
}
}  // namespace rt

namespace System {
using namespace Reflection;
static std::wstring W(String* s) { return s ? std::wstring(s->chars, s->chars + s->length) : std::wstring(); }
static std::string A(String* s) { return s ? s->ToUtf8() : ""; }
static int32_t len16(const char16_t* s) { int32_t l = 0; while (s[l]) l++; return l; }

void Array::Reverse(Array* a, int32_t start, int32_t len) {
    if (start < 0 || len < 0 || start + len > a->length) ThrowArgument("Array.Reverse");
    int32_t z = a->__elemSize(); auto* d = (char*)a->__data();
    for (int32_t i = start, j = start + len - 1; i < j; i++, j--) std::swap_ranges(d + i * z, d + (i + 1) * z, d + j * z);
}
// ---- String additions
String* String::Concat(Array1<String*>* p) { std::u16string r; for (auto* s : *p) if (s) r.append(s->chars, s->length); return FromUtf16(r.data(), (int32_t)r.size()); }
String* String::Concat(Array1<Object*>* p) { std::u16string r; for (auto* o : *p) if (o) if (auto* s = o->ToString()) r.append(s->chars, s->length); return FromUtf16(r.data(), (int32_t)r.size()); }
String* String::Concat(Collections::IEnumerable* p) { std::u16string r; for (auto* o : Each(p)) if (o) if (auto* s = o->ToString()) r.append(s->chars, s->length); return FromUtf16(r.data(), (int32_t)r.size()); }
String* String::Join(String* sep, Array1<Object*>* v) { auto* a = Array1<String*>::New(v->length); for (int32_t i = 0; i < v->length; i++) a->data[i] = v->data[i] ? v->data[i]->ToString() : nullptr; return Join(sep, a); }
int32_t String::Compare(String* a, String* b, bool ic) { return ic ? Compare(a ? a->ToUpper() : a, b ? b->ToUpper() : b) : Compare(a, b); }
int32_t String::Compare(String* a, String* b, StringComparison c) {
    bool ic = ((int32_t)c & 1) != 0;
    if (c >= StringComparison::Ordinal) return CompareOrdinal(ic && a ? a->ToUpper() : a, ic && b ? b->ToUpper() : b);
    return Compare(a, b, ic);
}
int32_t String::IndexOf(String* s, int32_t start) { if ((uint32_t)start > (uint32_t)length) ThrowIndexOutOfRange(); auto i = std::u16string_view(chars, length).find(std::u16string_view(s->chars, s->length), start); return i == std::u16string_view::npos ? -1 : (int32_t)i; }
int32_t String::LastIndexOf(String* s) { auto i = std::u16string_view(chars, length).rfind(std::u16string_view(s->chars, s->length)); return i == std::u16string_view::npos ? -1 : (int32_t)i; }
int32_t String::IndexOfAny(Array1<char16_t>* c) { for (int32_t i = 0; i < length; i++) for (auto x : *c) if (chars[i] == x) return i; return -1; }
Array1<String*>* String::Split(Array1<char16_t>* seps, StringSplitOptions o) { return Split(seps, INT_MAX, o); }
uint32_t UInt32::Parse(String* s) { int64_t v = Int64::Parse(s); if (v < 0 || v > 0xFFFFFFFFll) throw NewEx<OverflowException>(s); return (uint32_t)v; }
bool UInt32::TryParse(String* s, uint32_t& r) { int64_t v; bool ok = Int64::TryParse(s, v) && v >= 0 && v <= 0xFFFFFFFFll; r = ok ? (uint32_t)v : 0; return ok; }
uint64_t UInt64::Parse(String* s) { return std::strtoull(A(s).c_str(), nullptr, 10); }
static double num(Object* o) { double d; if (auto* b = dynamic_cast<BoxBase*>(o); b && b->__tryGetF64(d)) return d; int64_t i; if (auto* b = dynamic_cast<BoxBase*>(o); b && b->__tryGetI64(i)) return (double)i; if (auto* s = dynamic_cast<String*>(o)) return Double::Parse(s); if (!o) return 0; ThrowInvalidCast(); }
bool Convert::ToBoolean(Object* o) { if (auto* s = dynamic_cast<String*>(o)) return Boolean::Parse(s); return num(o) != 0; }
int32_t Convert::ToInt32(Object* o) { return ToInt32(num(o)); }
float Convert::ToSingle(Object* o) { return (float)num(o); }
int32_t Convert::ToInt32(String* s, int32_t base) { return (int32_t)std::strtoul(A(s).c_str(), nullptr, base); }
String* TimeSpan::ToString(String*) { return ToString(); }
String* Exception::get_StackTrace() {
    std::string s; char b[32];
    for (int32_t i = 0; i < traceDepth; i++) { std::snprintf(b, sizeof b, "%p ", trace[i]); s += b; }
    return String::FromUtf8(s.c_str());
}

// ---- Type
static bool has(BindingFlags f, BindingFlags x) { return ((int32_t)f & (int32_t)x) != 0; }
template <class M> static bool match(M* m, BindingFlags f) { return has(f, m->isStatic ? BindingFlags::Static : BindingFlags::Instance) && has(f, m->isPublic ? BindingFlags::Public : BindingFlags::NonPublic); }
static const BindingFlags kAll = BindingFlags::Public | BindingFlags::Instance | BindingFlags::Static;
// Members of the type itself, then of its bases (inherited statics are not returned by .NET).
template <class M> static Array1<M*>* collect(Type* t, Array* Type::*list, BindingFlags f, String* name) {
    auto* r = New<List<M*>>();
    for (Type* b = t; b; b = b->baseType) {
        b->ensureReflected();
        if (auto* a = (Array1<M*>*)(b->*list))
            for (auto* m : *a) {
                if (!m->declaringType) m->declaringType = b;
                if (!match(m, f) || (b != t && m->isStatic) || (name && !String::op_Equality(m->name, name))) continue;
                bool hidden = false;  // overridden or hidden by a member of a derived type
                if (b != t) for (int32_t i = 0; i < r->size && !hidden; i++) { auto* o = r->items->data[i]; hidden = String::op_Equality(o->name, m->name); if constexpr (requires { m->params; }) { hidden = hidden && o->params->length == m->params->length; for (int32_t k = 0; hidden && k < m->params->length; k++) hidden = o->params->data[k]->type == m->params->data[k]->type; } }
                if (!hidden) r->Add(m);
            }
        if (has(f, BindingFlags::DeclaredOnly)) break;
    }
    return r->ToArray();
}
Array1<FieldInfo*>* Type::GetFields(BindingFlags f) { return collect<FieldInfo>(this, &Type::fields, f, nullptr); }
FieldInfo* Type::GetField(String* n, BindingFlags f) { auto* a = collect<FieldInfo>(this, &Type::fields, f, n); return a->length ? a->data[0] : nullptr; }
Array1<PropertyInfo*>* Type::GetProperties() { return GetProperties(kAll); }
Array1<PropertyInfo*>* Type::GetProperties(BindingFlags f) { return collect<PropertyInfo>(this, &Type::props, f, nullptr); }
PropertyInfo* Type::GetProperty(String* n) { return GetProperty(n, kAll); }
PropertyInfo* Type::GetProperty(String* n, BindingFlags f) { auto* a = collect<PropertyInfo>(this, &Type::props, f, n); return a->length ? a->data[0] : nullptr; }
Array1<MethodInfo*>* Type::GetMethods() { return GetMethods(kAll); }
Array1<MethodInfo*>* Type::GetMethods(BindingFlags f) { return collect<MethodInfo>(this, &Type::methods, f, nullptr); }
MethodInfo* Type::GetMethod(String* n) { return GetMethod(n, kAll); }
MethodInfo* Type::GetMethod(String* n, BindingFlags f) {
    auto* a = collect<MethodInfo>(this, &Type::methods, f, n);
    if (a->length > 1) throw NewEx<Exception>(String::Concat(STR(u"Ambiguous match found: "), n));
    return a->length ? a->data[0] : nullptr;
}
// Library types carry no constructor table, only Type::create.
struct CreateCtor final : ConstructorInfo { Type* of = nullptr; };
ConstructorInfo* Type::GetConstructor(Array1<Type*>* types) {
    for (auto* c : *GetConstructors()) {
        bool ok = c->params->length == types->length;
        for (int32_t i = 0; ok && i < types->length; i++) ok = c->params->data[i]->type->IsAssignableFrom(types->data[i]);
        if (ok) return c;
    }
    if (types->length || !create || isValueType) return nullptr;
    auto* c = New<CreateCtor>(); c->name = STR(u".ctor"); c->params = Array1<ParameterInfo*>::New(0); c->of = this;
    return c;
}
ConstructorInfo* Type::GetConstructor(BindingFlags, Object*, Array1<Type*>* t, Object*) { return GetConstructor(t); }
Array1<MemberInfo*>* Type::FindMembers(MemberTypes k, BindingFlags f, Fn<bool(MemberInfo*, Object*)>* filter, Object* crit) {
    auto* r = New<List<MemberInfo*>>();
    auto add = [&](auto* a) { for (auto* m : *a) if (!filter || filter->Invoke(m, crit)) r->Add(m); };
    if ((int32_t)k & (int32_t)MemberTypes::Method) add(GetMethods(f));
    if ((int32_t)k & (int32_t)MemberTypes::Property) add(GetProperties(f));
    if ((int32_t)k & (int32_t)MemberTypes::Field) add(GetFields(f));
    return r->ToArray();
}
Array1<Type*>* Type::GetInterfaces() { return interfaces ? interfaces() : Array1<Type*>::New(0); }
Array1<Type*>* Type::GetGenericArguments() { return elementType && !isArray ? Array1<Type*>::Of({elementType}) : Array1<Type*>::New(0); }
Assembly* Type::get_Assembly() { return Assembly::GetExecutingAssembly(); }
String* Type::get_Namespace() { int32_t i = fullName->LastIndexOf(u'.'); return i < 0 ? String::Empty : fullName->Substring(0, i); }
Type* Type::GetType(String* n) { return GetType(n, false); }
Type* Type::GetType(String* n, bool throwOnError) {
    static auto* map = new std::unordered_map<std::u16string, Type* (*)()>();
    if (map->empty()) {
        for (int i = 0; i < rt::g_typeCount; i++) (*map)[rt::g_types[i].name] = rt::g_types[i].get;
        (*map)[u"System.Int32"] = &TypeOf<int32_t>; (*map)[u"System.Single"] = &TypeOf<float>; (*map)[u"System.Boolean"] = &TypeOf<bool>;
        (*map)[u"System.Char"] = &TypeOf<char16_t>; (*map)[u"System.String"] = &TypeOf<String>; (*map)[u"System.Object"] = &TypeOf<Object>;
    }
    std::u16string s(n->chars, n->length);
    if (auto c = s.find(u','); c != s.npos && s.find(u'[') == s.npos) s.resize(c);  // assembly-qualified
    auto it = map->find(s);
    if (it != map->end()) return it->second();
    if (throwOnError) throw NewEx<TypeLoadException>(n);
    return nullptr;
}

// ---- members
Array1<Object*>* MemberInfo::GetCustomAttributes(bool) { return attrs ? attrs() : Array1<Object*>::New(0); }
Array1<Object*>* MemberInfo::GetCustomAttributes(Type* t, bool) {
    auto* l = New<List<Object*>>();
    if (attrs) for (auto* o : *attrs()) if (t->IsInstanceOfType(o)) l->Add(o);
    return l->ToArray();
}
void MethodBase::check(Array1<Object*>*& a) {
    if (!a) a = Array1<Object*>::New(0);
    if (a->length != params->length) throw NewEx<ArgumentException>(String::Concat(STR(u"Parameter count mismatch: "), name));
}
// .NET converts an argument of a reflected call like an assignment does: int to float is fine, and null means zero for a number. Event scripts rely on it:
// a whole number in a script is an int whatever the method wants. The caller's array is left as it was.
static void convertArgs(Array1<ParameterInfo*>* params, Array1<Object*>*& args) {
    Array1<Object*>* own = nullptr;
    for (int32_t i = 0; i < args->length; i++) {
        Type* t = params->data[i]->type; Object* v = args->data[i]; Object* c = nullptr;
        bool f = t == TypeOf<float>(), d = t == TypeOf<double>(), l = t == TypeOf<int64_t>();
        if (!v) {
            if (f) c = box(0.0f); else if (d) c = box(0.0); else if (l) c = box((int64_t)0);
            else if (t == TypeOf<int32_t>()) c = box((int32_t)0); else if (t == TypeOf<bool>()) c = box(false);
        } else if ((f || d || l) && v->GetType() != t) {
            int64_t n; double x; auto* b = dynamic_cast<BoxBase*>(v);
            if (b && !isBoxed<bool>(v) && b->__tryGetI64(n)) c = f ? box((float)n) : d ? box((double)n) : box(n);
            else if (d && b && b->__tryGetF64(x)) c = box(x);
        }
        if (!c) continue;
        if (!own) { own = Array1<Object*>::New(args->length); for (int32_t j = 0; j < args->length; j++) own->data[j] = args->data[j]; }
        own->data[i] = c;
    }
    if (own) args = own;
}
// .NET hands an exception of the called method over inside a TargetInvocationException; the game reads its InnerException.
template <class F>
static Object* invoked(F f) {
    try { return f(); }
    catch (Exception* e) { throw NewEx<TargetInvocationException>(STR(u"Exception has been thrown by the target of an invocation."), e); }
}
Object* ConstructorInfo::Invoke(Array1<Object*>* a) {
    nn(this); check(a); convertArgs(params, a);
    if (auto* c = dynamic_cast<CreateCtor*>(this)) return c->of->create();
    return invoked([&] { return invoke(a); });
}
Object* MethodInfo::Invoke(Object* o, Array1<Object*>* a) { check(a); if (!isStatic && !o) ThrowNullReference(); convertArgs(params, a); return invoked([&] { return invoke(o, a); }); }
PropertyInfo* Reflection::MakeProp(const char16_t* n, Type* t, bool st, Object* (*get)(Object*), void (*set)(Object*, Object*), AttrsFn at) {
    auto* p = new PropertyInfo(); p->name = String::FromUtf16(n, len16(n)); p->type = t; p->isStatic = st; p->get = get; p->set = set; p->attrs = at; return p;
}
MethodInfo* Reflection::MakeMethod(const char16_t* n, Type* r, bool st, bool pub, std::initializer_list<ParameterInfo*> ps, Object* (*inv)(Object*, Array1<Object*>*), AttrsFn at) {
    auto* m = new MethodInfo(); m->name = String::FromUtf16(n, len16(n)); m->returnType = r; m->isStatic = st; m->isPublic = pub; m->params = Array1<ParameterInfo*>::Of(ps); m->invoke = inv; m->attrs = at; return m;
}
static MethodInfo* accessor(PropertyInfo* p) { auto* m = new MethodInfo(); m->name = p->name; m->isStatic = p->isStatic; m->params = Array1<ParameterInfo*>::New(0); m->returnType = p->type; return m; }
MethodInfo* PropertyInfo::GetGetMethod(bool) { return get ? accessor(this) : nullptr; }
MethodInfo* PropertyInfo::GetSetMethod(bool) { return set ? accessor(this) : nullptr; }
AssemblyName* Assembly::GetName() { return New<AssemblyName>(); }
String* Assembly::get_Location() { return IO::Path::Combine(AppContext::get_BaseDirectory(), STR(u"Owlboy.exe")); }
IO::Stream* Assembly::GetManifestResourceStream(String* name) {
    const char* d = std::getenv("OWL_RES");
    return IO::File::OpenRead(IO::Path::Combine(String::FromUtf8(d ? d : "res"), name));
}
Type* Attribute::__type() { static Type* t = Type::Create(u"Attribute", u"System.Attribute", Object::__type()); return t; }
Object* Activator::CreateInstance(Type* t) { if (!nn(t)->create) throw NewEx<MissingMemberException>(String::Concat(STR(u"No parameterless constructor: "), t->fullName)); return t->create(); }
Object* Activator::CreateInstance(Type* t, Array1<Object*>* a) {
    if (!a || !a->length) return CreateInstance(t);
    for (auto* c : *nn(t)->GetConstructors()) {
        bool ok = c->params->length == a->length;
        for (int32_t i = 0; ok && i < a->length; i++) ok = a->data[i] ? c->params->data[i]->type->IsInstanceOfType(a->data[i]) || c->params->data[i]->type == a->data[i]->GetType() : !c->params->data[i]->type->isValueType;
        if (ok) return c->invoke(a);
    }
    throw NewEx<MissingMemberException>(String::Concat(STR(u"No matching constructor: "), t->fullName));
}
AppDomain* AppDomain::get_CurrentDomain() { static AppDomain* d = new AppDomain(); return d; }
void GC::Collect() { ::rt::Collect(); }

// ---- Enum
bool Enum::__parse(Type* t, String* s, bool ic, int64_t& r) {
    auto* names = (Array1<String*>*)t->enumNames; auto* vals = (Array1<int64_t>*)t->enumValues;
    r = 0;
    if (!s) return false;
    bool any = false;
    for (auto* part : *s->Split(Array1<char16_t>::Of({u','}))) {
        auto* p = part->Trim(); bool ok = false;
        if (p->length == 0) return false;
        for (int32_t i = 0; i < names->length && !ok; i++)
            if (String::Equals(names->data[i], p, ic ? StringComparison::OrdinalIgnoreCase : StringComparison::Ordinal)) { r |= vals->data[i]; ok = true; }
        int64_t v;
        if (!ok && Int64::TryParse(p, v)) { r |= v; ok = true; }
        if (!ok) return false;
        any = true;
    }
    return any;
}
Object* Enum::Parse(Type* t, String* s, bool ic) {
    int64_t v;
    if (!s) throw NewEx<ArgumentNullException>(STR(u"value"));
    if (!__parse(t, s, ic, v)) throw NewEx<ArgumentException>(String::Concat(STR(u"Requested value was not found: "), s, STR(u" in "), t->fullName));
    return t->enumBox(v);
}
Array* Enum::GetValues(Type* t) { return t->enumArray(); }
Array1<String*>* Enum::GetNames(Type* t) { return ((Array1<String*>*)t->enumNames)->Clone(); }
static int64_t enumVal(Object* v) { int64_t i; if (auto* b = dynamic_cast<BoxBase*>(v); b && b->__tryGetI64(i)) return i; ThrowArgument("enum value"); }
String* Enum::GetName(Type* t, Object* v) { int64_t i = enumVal(v); auto* vals = (Array1<int64_t>*)t->enumValues; for (int32_t k = 0; k < vals->length; k++) if (vals->data[k] == i) return ((Array1<String*>*)t->enumNames)->data[k]; return nullptr; }
bool Enum::IsDefined(Type* t, Object* v) { if (auto* s = dynamic_cast<String*>(v)) { for (auto* n : *(Array1<String*>*)t->enumNames) if (String::op_Equality(n, s)) return true; return false; } return GetName(t, v) != nullptr; }
Object* Enum::ToObject(Type* t, int32_t v) { return t->enumBox(v); }

// ---- interop
intptr_t Runtime::InteropServices::GCHandle::AddrOfPinnedObject() {
    Object* o = *cell;
    if (!o) return 0;
    if (auto* a = dynamic_cast<Array*>(o)) return (intptr_t)a->__data();
    if (auto* s = dynamic_cast<String*>(o)) return (intptr_t)s->chars;
    if (auto* b = dynamic_cast<BoxBase*>(o)) return (intptr_t)b->__addr();
    ThrowArgument("object cannot be pinned");
}
using Runtime::InteropServices::Marshal;
intptr_t Marshal::AllocHGlobal(int32_t n) { return (intptr_t)std::malloc(n ? n : 1); }
void Marshal::FreeHGlobal(intptr_t p) { std::free((void*)p); }
intptr_t Marshal::StringToHGlobalAuto(String* s) { return s ? (intptr_t)strdup(s->ToUtf8()) : 0; }
int32_t Marshal::SizeOf(Type* t) { if (!t->size) throw NewEx<ArgumentException>(String::Concat(STR(u"Marshal.SizeOf: "), t->fullName)); return t->size; }
Object* Marshal::PtrToStructure(intptr_t p, Type* t) { return nn(t->fromPtr)((void*)p); }
void Marshal::StructureToPtr(Object* o, intptr_t p, bool) { auto* b = cast<BoxBase>(o); std::memcpy((void*)p, b->__addr(), SizeOf(o->GetType())); }

// ---- Encoding on raw buffers
int32_t Text::Encoding::GetBytes(char16_t* s, int32_t n, uint8_t* dst, int32_t cap) { auto* b = GetBytes(String::FromUtf16(s, n)); if (b->length > cap) ThrowArgument("GetBytes"); std::memcpy(dst, b->data, b->length); return b->length; }
int32_t Text::Encoding::GetChars(uint8_t* b, int32_t n, char16_t* dst, int32_t cap) { auto* s = GetString(b, n); if (s->length > cap) ThrowArgument("GetChars"); std::memcpy(dst, s->chars, s->length * 2); return s->length; }

// ---- Regex (patterns and text as one wchar_t per UTF-16 unit, so indexes match .NET)
namespace Text::RegularExpressions {
void Regex::__init(String* p) { __init(p, RegexOptions::None); }
void Regex::__init(String* p, RegexOptions o) {
    auto f = std::regex::ECMAScript;
    if ((int32_t)o & (int32_t)RegexOptions::IgnoreCase) f |= std::regex::icase;
    impl = new std::wregex(W(p), f);  // never freed; the game keeps its patterns in static fields
}
Regex* Regex::__get(String* p) {
    static auto* cache = New<Dictionary<String*, Regex*>>();
    Regex* r;
    if (!cache->TryGetValue(p, r)) { r = New<Regex>(p); cache->Add(p, r); }
    return r;
}
struct Match* Regex::Match_(String* in, int32_t start) {
    auto* m = New<struct Match>(); m->re = this; m->input = in; m->groups = New<GroupCollection>(); m->groups->l = New<List<Group*>>();
    std::wstring s = W(in); std::wsmatch r;
    if (start > in->length || !std::regex_search(s.cbegin() + start, s.cend(), r, *(std::wregex*)impl, start ? std::regex_constants::match_prev_avail : std::regex_constants::match_default)) return m;
    for (size_t i = 0; i < r.size(); i++) {
        auto* g = i ? New<Group>() : m; g->success = r[i].matched;
        if (g->success) { g->index = (int32_t)(r[i].first - s.cbegin()); g->value = in->Substring(g->index, (int32_t)r[i].length()); }
        m->groups->l->Add(g);
    }
    return m;
}
struct Match* Match::NextMatch() { return re->Match_(input, index + (value->length ? value->length : 1)); }
MatchCollection* Regex::Matches(String* in) { auto* c = New<MatchCollection>(); c->l = New<List<struct Match*>>(); for (auto* m = Match(in); m->success; m = m->NextMatch()) c->l->Add(m); return c; }
String* Regex::Replace(String* in, Fn<String*(struct Match*)>* f) {
    auto* sb = New<StringBuilder>(); int32_t at = 0;
    for (auto* m : *Matches(in)->l) { sb->Append(in->Substring(at, m->index - at)); sb->Append(f->Invoke(m)); at = m->index + m->value->length; }
    return sb->Append(in->Substring(at))->ToString();
}
String* Regex::Replace(String* in, String* rep) {
    auto* sb = New<StringBuilder>(); int32_t at = 0;
    for (auto* m : *Matches(in)->l) {
        sb->Append(in->Substring(at, m->index - at));
        for (int32_t i = 0; i < rep->length; i++)
            if (rep->chars[i] == '$' && i + 1 < rep->length && Char::IsDigit(rep->chars[i + 1])) sb->Append(m->groups->get_Item(rep->chars[++i] - '0')->value);
            else sb->Append(rep->chars[i]);
        at = m->index + m->value->length;
    }
    return sb->Append(in->Substring(at))->ToString();
}
Array1<String*>* Regex::Split(String* in) {
    auto* l = New<List<String*>>(); int32_t at = 0;
    for (auto* m : *Matches(in)->l) { l->Add(in->Substring(at, m->index - at)); for (int32_t i = 1; i < m->groups->get_Count(); i++) if (m->groups->get_Item(i)->success) l->Add(m->groups->get_Item(i)->value); at = m->index + m->value->length; }
    l->Add(in->Substring(at));
    return l->ToArray();
}
}  // namespace Text::RegularExpressions

// ---- MD5
Array1<uint8_t>* Security::Cryptography::MD5::ComputeHash(Array1<uint8_t>* in, int32_t at, int32_t n) {
    static const uint8_t S[] = {7, 12, 17, 22, 5, 9, 14, 20, 4, 11, 16, 23, 6, 10, 15, 21};
    std::string m((const char*)in->data + at, n); uint64_t bits = (uint64_t)n * 8; m += (char)0x80; while (m.size() % 64 != 56) m += '\0'; m.append((const char*)&bits, 8);
    uint32_t h[4] = {0x67452301, 0xefcdab89, 0x98badcfe, 0x10325476};
    for (size_t o = 0; o < m.size(); o += 64) {
        uint32_t w[16], a = h[0], b = h[1], c = h[2], d = h[3]; std::memcpy(w, m.data() + o, 64);
        for (uint32_t i = 0; i < 64; i++) {
            uint32_t f, g;
            if (i < 16) f = (b & c) | (~b & d), g = i; else if (i < 32) f = (d & b) | (~d & c), g = (5 * i + 1) % 16; else if (i < 48) f = b ^ c ^ d, g = (3 * i + 5) % 16; else f = c ^ (b | ~d), g = (7 * i) % 16;
            f += a + (uint32_t)(int64_t)std::floor(std::fabs(std::sin(i + 1.0)) * 4294967296.0) + w[g]; a = d; d = c; c = b; int r = S[i / 16 * 4 + i % 4]; b += (f << r) | (f >> (32 - r));
        }
        h[0] += a; h[1] += b; h[2] += c; h[3] += d;
    }
    auto* r = Array1<uint8_t>::New(16); std::memcpy(r->data, h, 16); return r;
}

// ---- files
DateTime IO::FileSystemInfo::get_LastWriteTime() { return File::GetLastWriteTime(path); }
void IO::DirectoryInfo::Create() { Directory::CreateDirectory(path); }
void IO::DirectoryInfo::Delete() { Directory::Delete(path); }
void IO::DirectoryInfo::Delete(bool r) { Directory::Delete(path, r); }
String* IO::DirectoryInfo::get_Name() { return Path::GetFileName(path); }
IO::DirectoryInfo* IO::DirectoryInfo::get_Parent() { return New<DirectoryInfo>(Path::GetDirectoryName(path)); }
Array1<IO::FileInfo*>* IO::DirectoryInfo::GetFiles() { return GetFiles(nullptr); }
Array1<IO::FileInfo*>* IO::DirectoryInfo::GetFiles(String* pat) { auto* f = pat ? Directory::GetFiles(path, pat) : Directory::GetFiles(path); auto* r = Array1<FileInfo*>::New(f->length); for (int32_t i = 0; i < f->length; i++) r->data[i] = New<FileInfo>(f->data[i]); return r; }
Array1<IO::DirectoryInfo*>* IO::DirectoryInfo::GetDirectories() { auto* f = Directory::GetDirectories(path); auto* r = Array1<DirectoryInfo*>::New(f->length); for (int32_t i = 0; i < f->length; i++) r->data[i] = New<DirectoryInfo>(f->data[i]); return r; }
void IO::FileInfo::Delete() { File::Delete(path); }
IO::DirectoryInfo* IO::FileInfo::get_Directory() { return New<DirectoryInfo>(Path::GetDirectoryName(path)); }
String* IO::FileInfo::get_DirectoryName() { return Path::GetDirectoryName(path); }
Array1<String*>* IO::Directory::GetFiles(String* p, String* pat, SearchOption o) {
    auto* l = New<List<String*>>(AsEnumerable(GetFiles(p, pat)));
    if (o == SearchOption::AllDirectories) for (auto* d : *GetDirectories(p)) l->AddRange(AsEnumerable(GetFiles(d, pat, o)));
    return l->ToArray();
}
String* IO::Directory::GetCurrentDirectory() { char b[4096]; return String::FromUtf8(getcwd(b, sizeof b)); }
void IO::Directory::SetCurrentDirectory(String* p) { if (chdir(p->ToUtf8())) throw NewEx<DirectoryNotFoundException>(p); }
void IO::File::AppendAllText(String* p, String* t) { auto* w = New<StreamWriter>(p, true); w->Write(t); w->Close(); }
}  // namespace System

// ---- LZ4 "pickle": one flag byte, size difference, raw LZ4 block
namespace K4os::Compression::LZ4 {
using namespace System;
Array1<uint8_t>* LZ4Pickler::Unpickle(Array1<uint8_t>* a, int32_t at, int32_t n) {
    if (n == 0) return Array1<uint8_t>::New(0);
    if (at < 0 || n < 0 || at + n > a->length) ThrowArgument("Unpickle");
    const uint8_t *p = a->data + at, *e = p + n; uint8_t flag = *p++;
    static const int L[] = {0, 1, 2, 4}; int dl = L[flag >> 6]; uint32_t diff = 0;
    if ((flag & 7) != 0 || e - p < dl) throw NewEx<InvalidDataException>(STR(u"Pickle is corrupted"));
    std::memcpy(&diff, p, dl); p += dl;
    int32_t size = (int32_t)(e - p) + (int32_t)diff;
    if (size <= 0) throw NewEx<InvalidDataException>(STR(u"Pickle is corrupted"));
    auto* r = Array1<uint8_t>::New(0);  // the memory is not cleared first: all of it is written below
    r->data = (uint8_t*)::rt::GcAlloc((size_t)size, true);
    if (!r->data) r->data = (uint8_t*)::rt::AllocFailed((size_t)size, true);
    r->length = size;
    if (!diff) std::memcpy(r->data, p, e - p);
    else if (!::rt::Lz4Decode(p, e - p, r->data, (size_t)size)) throw NewEx<InvalidDataException>(STR(u"LZ4 block is corrupted"));
    return r;
}
Array1<uint8_t>* LZ4Pickler::Pickle(uint8_t* p, int32_t n, LZ4Level) { if (!n) return Array1<uint8_t>::New(0); auto* r = Array1<uint8_t>::New(n + 1); std::memcpy(r->data + 1, p, n); return r; }
}  // namespace K4os::Compression::LZ4

// ---------------------------------------------------------------- later additions
namespace System {
void ThrowArraySize() { Throw(NewEx<OutOfMemoryException>(STR(u"array size out of range"))); }
String* Text::RegularExpressions::Regex::Replace(String* in, String* rep, int32_t count) {
    auto* m = Matches(in); auto* sb = New<Text::StringBuilder>(); int32_t at = 0;
    for (int32_t i = 0; i < m->get_Count() && count != 0; i++, count--) {
        auto* x = m->get_Item(i);
        for (int32_t j = 0; j < rep->length; j++) if (rep->chars[j] == u'$') ::rt::MissingNative("Regex.Replace with count and $ group");
        sb->Append(in->Substring(at, x->index - at))->Append(rep); at = x->index + x->value->length;
    }
    return sb->Append(in->Substring(at))->ToString();
}
String* String::FromChars(Array1<char16_t>* a, int32_t start, int32_t len) {
    if (start < 0 || len < 0 || start + len > a->length) ThrowArgument("String");
    return FromUtf16(a->data + start, len);
}
String* String::Join(String* sep, Collections::IEnumerable* values) {
    auto* sb = New<Text::StringBuilder>();
    bool first = true;
    for (Object* v : Each(values)) { if (!first) sb->Append(sep); first = false; if (v) sb->Append(v->ToString()); }
    return sb->ToString();
}
uint8_t Byte::Parse(String* s, Globalization::NumberStyles st) { return (int32_t)st & 512 ? Convert::ToByte(s, 16) : Parse(s); }
String* Convert::ToString(int64_t v, int32_t base) {
    if (base == 10) return ToStr(v);
    char b[65]; int n = 64; b[64] = 0; uint64_t u = (uint64_t)v;
    do { b[--n] = "0123456789abcdef"[u % base]; u /= base; } while (u);
    return String::FromUtf8(b + n);
}
void Environment::SetEnvironmentVariable(String* name, String* value) { if (value) setenv(name->ToUtf8(), value->ToUtf8(), 1); else unsetenv(name->ToUtf8()); }
OperatingSystem* Environment::get_OSVersion() { return New<OperatingSystem>(); }
Array1<String*>* Environment::GetCommandLineArgs() { return Array1<String*>::Of({STR(u"Owlboy.exe")}); }
String* Environment::get_CurrentDirectory() { return IO::Directory::GetCurrentDirectory(); }
Text::Encoding* Text::Encoding::get_Unicode() { static Encoding* e = [] { auto* e = New<Encoding>(); e->utf16 = true; return e; }(); return e; }
Array1<String*>* IO::Directory::GetDirectories(String* path, String* pattern) {
    if (!String::op_Equality(pattern, STR(u"*"))) ::rt::MissingNative("Directory.GetDirectories pattern");
    return GetDirectories(path);
}
Array1<IO::FileInfo*>* IO::DirectoryInfo::GetFiles(String* pattern, SearchOption o) {
    auto* f = Directory::GetFiles(path, pattern, o); auto* r = Array1<FileInfo*>::New(f->length);
    for (int32_t i = 0; i < f->length; i++) r->data[i] = New<FileInfo>(f->data[i]);
    return r;
}
}  // namespace System
