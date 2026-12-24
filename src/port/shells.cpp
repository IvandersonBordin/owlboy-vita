// Bodies for the few shell classes (build/portinc/stubs.h) that a run reaches. Everything else in stubs.h stays undefined on
// purpose: calling it stops the program with "FATAL: call to unimplemented function" (main.cpp).
#include "rt/all.h"
#include "rt/extra.h"
#include "rt/sharpfont.h"
#include "stubs.h"
#define SHELL_TYPE(T, NAME, BASE) \
    ::System::Type* T::__type() { static ::System::Type* t = ::System::Type::Create(u"" NAME, u"" NAME, BASE); return t; }
#define SHELL_CLASS(T, NAME, B) SHELL_TYPE(T, NAME, B::__type()) ::System::Type* T::GetType() { return __type(); } void T::__init() {}

// Same answer as the real library when the Steam client is not running.
bool Steamworks::SteamAPI::Init() { return false; }

// Owlboy.Properties.Settings has no settings, it is only created.
SHELL_CLASS(System::Configuration::SettingsBase, "SettingsBase", ::System::Object)
SHELL_CLASS(System::Configuration::ApplicationSettingsBase, "ApplicationSettingsBase", ::System::Configuration::SettingsBase)
System::Configuration::SettingsBase* System::Configuration::SettingsBase::Synchronized(SettingsBase* s) { return s; }

// Design-time converters of FNA: constructed through attributes only.
SHELL_CLASS(System::ComponentModel::TypeConverter, "TypeConverter", ::System::Object)
SHELL_CLASS(System::ComponentModel::ExpandableObjectConverter, "ExpandableObjectConverter", ::System::ComponentModel::TypeConverter)
SHELL_TYPE(System::ComponentModel::ITypeDescriptorContext, "ITypeDescriptorContext", nullptr)
bool System::ComponentModel::ITypeDescriptorContext::OnComponentChanging() { return false; }
SHELL_TYPE(System::IAsyncResult, "IAsyncResult", nullptr)
bool System::IAsyncResult::get_IsCompleted() { ::rt::MissingNative("IAsyncResult.IsCompleted"); }
SHELL_TYPE(System::Collections::DictionaryEntry, "DictionaryEntry", nullptr)

// SteamCloud builds these ids before SteamAPI.Init; they are only read after a successful Init, which never happens here
// (op_Explicit and the rest stay undefined).
Steamworks::CGameID::CGameID(uint64_t) {}
Steamworks::AppId_t::AppId_t(uint32_t) {}
