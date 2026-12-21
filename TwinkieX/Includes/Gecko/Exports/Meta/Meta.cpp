#include "pch.h"
#include "Meta.h"
#include <Gecko/Exports/GeckoAutoExport.h>
#include <Gecko/ScriptFiles.h>
#include <Gecko/Exports/Math/Math.h>
#include <Gecko/Exports/Global/Global.h>
#include <Gecko/GameCallbacks.h>
#include <Version.h>
#include <Utils/Offsets.h>
#include <Utils/Folders.h>
#include <Twinkie/Twinkie.h>
#include <ModuleApi/Meta.h>
#include <ModuleApi/Coroutines.h>
#include <ModuleApi/Settings.h>
#include <Modules/IModule.h>
#include <shellapi.h>
#include <tomlplusplus/toml.hpp>
#include <charconv>
#include <fstream>

namespace Gecko::Exports::Meta
{
	static std::vector<GeckoExport> s_Exports;
	static asIScriptEngine* s_Engine = nullptr;

#define META_FN(Decl_, Fn_) GECKO_EXPORT_FN(s_Exports, "Meta", Decl_, Fn_)
#define PLUGIN_METHOD(Decl_, Fn_) GECKO_EXPORT_METHOD(s_Exports, "Meta", "Plugin", Decl_, asFUNCTION(Fn_), asCALL_CDECL_OBJLAST)
#define UNLOADEDPLUGININFO_BEHAVIOUR(Beh_, Decl_, Fn_) GECKO_EXPORT_BEHAVIOUR(s_Exports, "Meta", "UnloadedPluginInfo", Beh_, Decl_, asFUNCTION(Fn_), asCALL_CDECL_OBJLAST)
#define UNLOADEDPLUGININFO_METHOD(Decl_, Fn_) GECKO_EXPORT_METHOD(s_Exports, "Meta", "UnloadedPluginInfo", Decl_, asFUNCTION(Fn_), asCALL_CDECL_OBJLAST)
#define UNLOADEDPLUGININFO_PROP(Decl_, Offset_) GECKO_EXPORT_PROP(s_Exports, "Meta", "UnloadedPluginInfo", Decl_, Offset_)
#define SETTING_METHOD(Decl_, Fn_) GECKO_EXPORT_METHOD(s_Exports, "Meta", "PluginSetting", Decl_, asFUNCTION(Fn_), asCALL_CDECL_OBJLAST)
#define INDEX_METHOD(Decl_, Fn_) GECKO_EXPORT_METHOD(s_Exports, "Meta", "PluginIndex", Decl_, asFUNCTION(Fn_), asCALL_CDECL_OBJLAST)
#define INDEXITEM_BEHAVIOUR(Beh_, Decl_, Fn_) GECKO_EXPORT_BEHAVIOUR(s_Exports, "Meta", "PluginIndexItem", Beh_, Decl_, asFUNCTION(Fn_), asCALL_CDECL_OBJLAST)
#define INDEXITEM_METHOD(Decl_, Fn_) GECKO_EXPORT_METHOD(s_Exports, "Meta", "PluginIndexItem", Decl_, asFUNCTION(Fn_), asCALL_CDECL_OBJLAST)

	enum class PluginType : int32_t
	{
		Unknown,
		Legacy,
		Folder,
		Zip,
	};

	enum class PluginSource : int32_t
	{
		Unknown,
		ApplicationFolder,
		UserFolder,
	};

	struct UnloadedPluginInfo
	{
		std::string Path;
		std::string ID;
		PluginSource Source = PluginSource::Unknown;
		PluginType Type = PluginType::Unknown;
	};

	struct PluginIndexItem
	{
		std::string ID;
		std::string Path;
		PluginType Type = PluginType::Unknown;
		PluginSource Source = PluginSource::Unknown;
	};

	class PluginIndex
	{
		size_t RefCount = 1;

	public:
		struct Entry
		{
			PluginIndexItem Item;
			std::vector<std::string> Dependencies;
			std::vector<std::string> Blocks;
		};

		std::map<uint64_t, Entry> Entries;

		void AddRef() { RefCount++; }
		void Release() { if (!--RefCount) delete this; }
	};

	static std::string ToStr(const std::u8string& Str)
	{
		return std::string((const char*)Str.data(), Str.size());
	}

	static CScriptArray* ToStringArray(const std::vector<std::string>& Strings)
	{
		CScriptArray* Array = CScriptArray::Create(s_Engine->GetTypeInfoByDecl("array<string>"), (asUINT)Strings.size());
		for (asUINT Idx = 0; Idx < Strings.size(); Idx++) Array->SetValue(Idx, (void*)&Strings[Idx]);
		return Array;
	}

	static PluginType TypeOf(const Script& Plugin)
	{
		std::error_code Error;
		return std::filesystem::is_directory(Plugin.ScriptPath, Error) ? PluginType::Folder : PluginType::Zip;
	}

	static bool IsLoaded(const Script& Plugin)
	{
		return Plugin.LoadError.empty();
	}

	static void SetPluginEnabled(Script* Self, bool Enabled)
	{
		if (!TheScriptManager) return;
		TheScriptManager->SetEnabled(TheScriptManager->IndexOf(Self), Enabled);
	}

	static std::string Plugin_GetID(Script* Self) { return ToStr(Self->Id); }
	static PluginType Plugin_GetType(Script* Self) { return TypeOf(*Self); }
	static std::string Plugin_GetName(Script* Self) { return ToStr(Self->DisplayName); }
	static std::string Plugin_GetAuthor(Script* Self) { return Self->Manifest.Author; }
	static std::string Plugin_GetCategory(Script* Self) { return Self->Manifest.Category; }
	static CScriptArray* Plugin_GetBlocks(Script* Self) { return ToStringArray(Self->Manifest.Blocks); }
	static CScriptArray* Plugin_GetDependencies(Script* Self) { return ToStringArray(Self->Manifest.Dependencies); }
	static CScriptArray* Plugin_GetOptionalDependencies(Script* Self) { return ToStringArray(Self->Manifest.OptionalDependencies); }
	static bool Plugin_GetHasManifest(Script* Self) { return Self->Manifest.Present; }
	static int32_t Plugin_GetSignatureLevel(Script*) { return 1; }
	static int32_t Plugin_GetSiteID(Script* Self) { return (int32_t)Self->Manifest.SiteId; }
	static std::string Plugin_GetVersion(Script* Self) { return Self->Manifest.Version; }
	static bool Plugin_GetEssential(Script* Self) { return Self->Manifest.Essential; }
	static PluginSource SourceOf(const Script& Plugin) { return Plugin.FromApplicationFolder ? PluginSource::ApplicationFolder : PluginSource::UserFolder; }
	static PluginSource Plugin_GetSource(Script* Self) { return SourceOf(*Self); }
	static std::string Plugin_GetSourcePath(Script* Self) { return ToStr(Self->ScriptPath.u8string()); }
	static bool Plugin_GetEnabled(Script* Self) { return Self->Enabled; }
	static void Plugin_SetEnabled(bool Enabled, Script* Self) { SetPluginEnabled(Self, Enabled); }
	static bool Plugin_GetFavorite(Script* Self) { return Self->Favorite; }
	static void Plugin_SetFavorite(bool Favorite, Script* Self) { if (TheScriptManager) TheScriptManager->SetFavorite(*Self, Favorite); }
	static bool Plugin_GetUnstable(Script* Self) { return Self->Unstable; }
	static void Plugin_Enable(Script* Self) { SetPluginEnabled(Self, true); }
	static void Plugin_Disable(Script* Self) { SetPluginEnabled(Self, false); }

	static CScriptArray* Plugin_GetSettings(Script* Self)
	{
		CScriptArray* Array = CScriptArray::Create(s_Engine->GetTypeInfoByDecl("array<Meta::PluginSetting@>"));
		for (const auto& Setting : Self->Settings)
		{
			PluginSetting* Handle = Setting.get();
			Array->InsertLast(&Handle);
		}
		return Array;
	}

	static PluginSetting* Plugin_GetSetting(const std::string& VarName, Script* Self)
	{
		for (const auto& Setting : Self->Settings)
		{
			if (Setting->VarName == VarName) return Setting.get();
		}
		return nullptr;
	}

	static bool Plugin_HasVisibleSettings(Script* Self)
	{
		return std::any_of(Self->Settings.begin(), Self->Settings.end(), [](const std::shared_ptr<PluginSetting>& Setting) { return !Setting->Hidden; });
	}

	static bool CheckSettingType(const PluginSetting* Self, SettingType Type)
	{
		if (Self->Type == Type && Self->Address) return true;
		if (asIScriptContext* Ctx = asGetActiveContext()) Ctx->SetException("Trying to read from setting with wrong type!");
		return false;
	}

	template <typename T>
	static T ReadSetting(const PluginSetting* Self, SettingType Type)
	{
		T Value{};
		if (CheckSettingType(Self, Type)) std::memcpy(&Value, Self->Address, sizeof(T));
		return Value;
	}

	template <typename T>
	static void WriteSetting(PluginSetting* Self, SettingType Type, const T& Value)
	{
		if (CheckSettingType(Self, Type)) std::memcpy(Self->Address, &Value, sizeof(T));
	}

#define SETTING_VALUE(Name_, T_, Type_) \
	static T_ Setting_Read##Name_(PluginSetting* Self) { return ReadSetting<T_>(Self, SettingType::Type_); } \
	static void Setting_Write##Name_(T_ Value, PluginSetting* Self) { WriteSetting(Self, SettingType::Type_, Value); }
#define SETTING_VALUE_REF(Name_, T_, Type_) \
	static T_ Setting_Read##Name_(PluginSetting* Self) { return ReadSetting<T_>(Self, SettingType::Type_); } \
	static void Setting_Write##Name_(const T_& Value, PluginSetting* Self) { WriteSetting(Self, SettingType::Type_, Value); }

	SETTING_VALUE(Bool, bool, Bool)
	SETTING_VALUE(Enum, int32_t, Enum)
	SETTING_VALUE(Float, float, Float)
	SETTING_VALUE(Double, double, Double)
	SETTING_VALUE(Int8, int8_t, Int8)
	SETTING_VALUE(Int16, int16_t, Int16)
	SETTING_VALUE(Int32, int32_t, Int32)
	SETTING_VALUE(Uint8, uint8_t, Uint8)
	SETTING_VALUE(Uint16, uint16_t, Uint16)
	SETTING_VALUE(Uint32, uint32_t, Uint32)
	SETTING_VALUE_REF(Vec2, Math::vec2, Vec2)
	SETTING_VALUE_REF(Vec3, Math::vec3, Vec3)
	SETTING_VALUE_REF(Vec4, Math::vec4, Vec4)

	static int32_t Setting_ReadEnumName(std::string& Name, PluginSetting* Self)
	{
		if (!CheckSettingType(Self, SettingType::Enum)) return 0;

		int32_t Value = *(const int32_t*)Self->Address;
		Name = SettingEnumValueName(Self->EnumType, Value);
		return Value;
	}

	static std::string Setting_ReadString(PluginSetting* Self)
	{
		return CheckSettingType(Self, SettingType::String) ? *(const std::string*)Self->Address : std::string();
	}

	static void Setting_WriteString(const std::string& Value, PluginSetting* Self)
	{
		if (CheckSettingType(Self, SettingType::String)) *(std::string*)Self->Address = Value;
	}

	static std::string Setting_GetNamespace(PluginSetting* Self) { return Self->Namespace; }
	static std::string Setting_GetVarName(PluginSetting* Self) { return Self->VarName; }
	static std::string Setting_GetName(PluginSetting* Self) { return Self->Name; }
	static SettingType Setting_GetType(PluginSetting* Self) { return Self->Type; }
	static std::string Setting_GetTypeName(PluginSetting* Self) { return Self->TypeName; }
	static std::string Setting_GetDescription(PluginSetting* Self) { return Self->Description; }
	static std::string Setting_GetCategory(PluginSetting* Self) { return Self->Category; }
	static bool Setting_GetVisible(PluginSetting* Self) { return !Self->Hidden; }

	static void Setting_Reset(PluginSetting* Self)
	{
		Self->Reset();
	}

	static void Setting_Render(PluginSetting* Self)
	{
		if (TheScriptManager && TheScriptManager->IsExecutingRenderCallback()) RenderSetting(*Self);
	}

	static void SaveSettings()
	{
		if (TheScriptManager) TheScriptManager->SaveSettings();
	}

	static void OpenSettings(Script* Plugin)
	{
		if (TheScriptManager) TheScriptManager->OpenSettings(Plugin ? Plugin : CallingScript());
	}

	static Script* ExecutingPlugin()
	{
		return CallingScript();
	}

	static std::vector<Script*> LoadedPlugins()
	{
		std::vector<Script*> Plugins;
		if (!TheScriptManager) return Plugins;

		for (Script& Plugin : TheScriptManager->AllScripts())
		{
			if (IsLoaded(Plugin)) Plugins.push_back(&Plugin);
		}
		return Plugins;
	}

	static CScriptArray* AllPlugins()
	{
		CScriptArray* Array = CScriptArray::Create(s_Engine->GetTypeInfoByDecl("array<Meta::Plugin@>"));
		for (Script* Handle : LoadedPlugins()) Array->InsertLast(&Handle);
		return Array;
	}

	static std::vector<UnloadedPluginInfo> CollectUnloadedPlugins()
	{
		std::vector<UnloadedPluginInfo> Infos;
		if (!TheScriptManager) return Infos;

		std::vector<std::filesystem::path> Known;
		for (Script& Plugin : TheScriptManager->AllScripts())
		{
			Known.push_back(Plugin.ScriptPath);
			if (IsLoaded(Plugin)) continue;
			Infos.push_back({ ToStr(Plugin.ScriptPath.u8string()), ToStr(Plugin.Id), SourceOf(Plugin), TypeOf(Plugin) });
		}

		for (bool FromApplicationFolder : { true, false })
		{
			std::error_code Error;
			const std::filesystem::path& Folder = FromApplicationFolder ? TheScriptManager->ApplicationScriptsPath : TheScriptManager->UserScriptsPath;
			if (not FromApplicationFolder) Folders::Ensure(Folder);
			for (const auto& Entry : std::filesystem::directory_iterator(Folder, Error))
			{
				bool IsFolder = Entry.is_directory(Error);
				if (not IsFolder and Entry.path().extension() != ".op") continue;
				if (std::any_of(Known.begin(), Known.end(), [&Entry](const std::filesystem::path& Path) { std::error_code Same; return std::filesystem::equivalent(Path, Entry.path(), Same); })) continue;
				std::filesystem::path Id = IsFolder ? Entry.path().filename() : Entry.path().stem();
				Infos.push_back({ ToStr(Entry.path().u8string()), ToStr(Id.u8string()), FromApplicationFolder ? PluginSource::ApplicationFolder : PluginSource::UserFolder, IsFolder ? PluginType::Folder : PluginType::Zip });
			}
		}
		return Infos;
	}

	static CScriptArray* UnloadedPlugins()
	{
		CScriptArray* Array = CScriptArray::Create(s_Engine->GetTypeInfoByDecl("array<Meta::UnloadedPluginInfo>"));
		for (UnloadedPluginInfo& Info : CollectUnloadedPlugins()) Array->InsertLast(&Info);
		return Array;
	}

	static Script* GetPluginFromID(const std::string& Id)
	{
		Script* Plugin = TheScriptManager ? TheScriptManager->FindScript(Id) : nullptr;
		return Plugin and IsLoaded(*Plugin) ? Plugin : nullptr;
	}

	static Script* GetPluginFromSiteID(int32_t SiteId)
	{
		if (!TheScriptManager or SiteId == 0) return nullptr;
		for (Script& Plugin : TheScriptManager->AllScripts())
		{
			if (IsLoaded(Plugin) and Plugin.Manifest.SiteId == SiteId) return &Plugin;
		}
		return nullptr;
	}

	static bool IsDeveloperMode()
	{
		return gTwinkie.Options.DeveloperMode;
	}

	static void UnloadedPluginInfo_Construct(UnloadedPluginInfo* Self) { new (Self) UnloadedPluginInfo(); }
	static void UnloadedPluginInfo_ConstructCopy(const UnloadedPluginInfo& Other, UnloadedPluginInfo* Self) { new (Self) UnloadedPluginInfo(Other); }
	static void UnloadedPluginInfo_Destruct(UnloadedPluginInfo* Self) { Self->~UnloadedPluginInfo(); }
	static UnloadedPluginInfo& UnloadedPluginInfo_Assign(const UnloadedPluginInfo& Other, UnloadedPluginInfo* Self) { return *Self = Other; }

	/*
	!CompatMeta
	for     Meta
	with    Plugin@ ExecutingPlugin()
	with    Plugin@[]@ AllPlugins()
	with    Plugin@ GetPluginFromID(const string&in id)
	with    Plugin@ GetPluginFromSiteID(int siteID)
	being   function
	declare full
	since   v1.0.0
	!CompatMeta
	*/
	META_FN("Plugin@ ExecutingPlugin()", ExecutingPlugin);
	META_FN("Plugin@[]@ AllPlugins()", AllPlugins);
	META_FN("Plugin@ GetPluginFromID(const string&in id)", GetPluginFromID);
	META_FN("Plugin@ GetPluginFromSiteID(int siteID)", GetPluginFromSiteID);

	/*
	!CompatMeta
	for     Meta
	with    bool IsDeveloperMode()
	being   function
	declare full
	since   v1.0.0
	!CompatMeta
	*/
	META_FN("bool IsDeveloperMode()", IsDeveloperMode);

	/*
	!CompatMeta
	for     Meta
	with    string get_ID()
	with    Meta::PluginType get_Type()
	with    string get_Name()
	with    string get_Author()
	with    string get_Category()
	with    string[]@ get_Blocks()
	with    string[]@ get_Dependencies()
	with    string[]@ get_OptionalDependencies()
	with    bool get_HasManifest()
	with    int get_SiteID()
	with    string get_Version()
	with    bool get_Essential()
	with    string get_SourcePath()
	with    bool get_Enabled()
	with    void set_Enabled(bool)
	with    void Enable()
	with    void Disable()
	being   method
	of      Plugin
	declare full
	since   v1.0.0
	!CompatMeta
	*/
	PLUGIN_METHOD("string get_ID() property", Plugin_GetID);
	PLUGIN_METHOD("Meta::PluginType get_Type() property", Plugin_GetType);
	PLUGIN_METHOD("string get_Name() property", Plugin_GetName);
	PLUGIN_METHOD("string get_Author() property", Plugin_GetAuthor);
	PLUGIN_METHOD("string get_Category() property", Plugin_GetCategory);
	PLUGIN_METHOD("string[]@ get_Blocks() property", Plugin_GetBlocks);
	PLUGIN_METHOD("string[]@ get_Dependencies() property", Plugin_GetDependencies);
	PLUGIN_METHOD("string[]@ get_OptionalDependencies() property", Plugin_GetOptionalDependencies);
	PLUGIN_METHOD("bool get_HasManifest() property", Plugin_GetHasManifest);
	PLUGIN_METHOD("int get_SiteID() property", Plugin_GetSiteID);
	PLUGIN_METHOD("string get_Version() property", Plugin_GetVersion);
	PLUGIN_METHOD("bool get_Essential() property", Plugin_GetEssential);
	PLUGIN_METHOD("string get_SourcePath() property", Plugin_GetSourcePath);
	PLUGIN_METHOD("bool get_Enabled() property", Plugin_GetEnabled);
	PLUGIN_METHOD("void set_Enabled(bool) property", Plugin_SetEnabled);
	PLUGIN_METHOD("void Enable()", Plugin_Enable);
	PLUGIN_METHOD("void Disable()", Plugin_Disable);

	/*
	!CompatMeta
	for     Meta
	with    int get_SignatureLevel()
	being   method
	of      Plugin
	declare full
	since   v1.0.0
	!CompatMeta
	*/
	PLUGIN_METHOD("int get_SignatureLevel() property", Plugin_GetSignatureLevel);

	/*
	!CompatMeta
	for     Meta
	with    Meta::PluginSource get_Source()
	being   method
	of      Plugin
	declare full
	since   v1.0.0
	!CompatMeta
	*/
	PLUGIN_METHOD("Meta::PluginSource get_Source() property", Plugin_GetSource);

	/*
	!CompatMeta
	for     Meta
	with    bool get_Favorite()
	with    void set_Favorite(bool)
	with    Meta::PluginSetting@[]@ GetSettings()
	with    Meta::PluginSetting@ GetSetting(const string&in varName)
	with    bool HasVisibleSettings()
	being   method
	of      Plugin
	declare full
	since   v1.0.0
	!CompatMeta
	*/
	PLUGIN_METHOD("bool get_Favorite() property", Plugin_GetFavorite);
	PLUGIN_METHOD("void set_Favorite(bool) property", Plugin_SetFavorite);
	PLUGIN_METHOD("Meta::PluginSetting@[]@ GetSettings()", Plugin_GetSettings);
	PLUGIN_METHOD("Meta::PluginSetting@ GetSetting(const string&in varName)", Plugin_GetSetting);
	PLUGIN_METHOD("bool HasVisibleSettings()", Plugin_HasVisibleSettings);

	/*
	!CompatMeta
	for     Meta
	with    void OpenSettings(Plugin@ plugin = null)
	with    void SaveSettings()
	being   function
	declare full
	since   v1.0.0
	!CompatMeta
	*/
	META_FN("void OpenSettings(Plugin@ plugin = null)", OpenSettings);
	META_FN("void SaveSettings()", SaveSettings);

	/*
	!CompatMeta
	for     Meta
	with    string get_Namespace()
	with    string get_VarName()
	with    string get_Name()
	with    Meta::PluginSettingType get_Type()
	with    string get_TypeName()
	with    string get_Description()
	with    string get_Category()
	with    bool get_Visible()
	with    void Reset()
	with    void Render()
	with    bool ReadBool()
	with    int ReadEnum()
	with    int ReadEnum(string&out name)
	with    float ReadFloat()
	with    double ReadDouble()
	with    int8 ReadInt8()
	with    int16 ReadInt16()
	with    int ReadInt32()
	with    string ReadString()
	with    vec2 ReadVec2()
	with    vec3 ReadVec3()
	with    vec4 ReadVec4()
	with    uint8 ReadUint8()
	with    uint16 ReadUint16()
	with    uint ReadUint32()
	with    void WriteBool(bool)
	with    void WriteEnum(int)
	with    void WriteFloat(float)
	with    void WriteDouble(double)
	with    void WriteInt8(int8)
	with    void WriteInt16(int16)
	with    void WriteInt32(int)
	with    void WriteString(const string&in)
	with    void WriteVec2(const vec2&in)
	with    void WriteVec3(const vec3&in)
	with    void WriteVec4(const vec4&in)
	with    void WriteUint8(uint8)
	with    void WriteUint16(uint16)
	with    void WriteUint32(uint)
	being   method
	of      PluginSetting
	declare full
	since   v1.0.0
	!CompatMeta
	*/
	SETTING_METHOD("string get_Namespace() property", Setting_GetNamespace);
	SETTING_METHOD("string get_VarName() property", Setting_GetVarName);
	SETTING_METHOD("string get_Name() property", Setting_GetName);
	SETTING_METHOD("Meta::PluginSettingType get_Type() property", Setting_GetType);
	SETTING_METHOD("string get_TypeName() property", Setting_GetTypeName);
	SETTING_METHOD("string get_Description() property", Setting_GetDescription);
	SETTING_METHOD("string get_Category() property", Setting_GetCategory);
	SETTING_METHOD("bool get_Visible() property", Setting_GetVisible);
	SETTING_METHOD("void Reset()", Setting_Reset);
	SETTING_METHOD("void Render()", Setting_Render);
	SETTING_METHOD("bool ReadBool()", Setting_ReadBool);
	SETTING_METHOD("int ReadEnum()", Setting_ReadEnum);
	SETTING_METHOD("int ReadEnum(string&out name)", Setting_ReadEnumName);
	SETTING_METHOD("float ReadFloat()", Setting_ReadFloat);
	SETTING_METHOD("double ReadDouble()", Setting_ReadDouble);
	SETTING_METHOD("int8 ReadInt8()", Setting_ReadInt8);
	SETTING_METHOD("int16 ReadInt16()", Setting_ReadInt16);
	SETTING_METHOD("int ReadInt32()", Setting_ReadInt32);
	SETTING_METHOD("string ReadString()", Setting_ReadString);
	SETTING_METHOD("vec2 ReadVec2()", Setting_ReadVec2);
	SETTING_METHOD("vec3 ReadVec3()", Setting_ReadVec3);
	SETTING_METHOD("vec4 ReadVec4()", Setting_ReadVec4);
	SETTING_METHOD("uint8 ReadUint8()", Setting_ReadUint8);
	SETTING_METHOD("uint16 ReadUint16()", Setting_ReadUint16);
	SETTING_METHOD("uint ReadUint32()", Setting_ReadUint32);
	SETTING_METHOD("void WriteBool(bool)", Setting_WriteBool);
	SETTING_METHOD("void WriteEnum(int)", Setting_WriteEnum);
	SETTING_METHOD("void WriteFloat(float)", Setting_WriteFloat);
	SETTING_METHOD("void WriteDouble(double)", Setting_WriteDouble);
	SETTING_METHOD("void WriteInt8(int8)", Setting_WriteInt8);
	SETTING_METHOD("void WriteInt16(int16)", Setting_WriteInt16);
	SETTING_METHOD("void WriteInt32(int)", Setting_WriteInt32);
	SETTING_METHOD("void WriteString(const string&in)", Setting_WriteString);
	SETTING_METHOD("void WriteVec2(const vec2&in)", Setting_WriteVec2);
	SETTING_METHOD("void WriteVec3(const vec3&in)", Setting_WriteVec3);
	SETTING_METHOD("void WriteVec4(const vec4&in)", Setting_WriteVec4);
	SETTING_METHOD("void WriteUint8(uint8)", Setting_WriteUint8);
	SETTING_METHOD("void WriteUint16(uint16)", Setting_WriteUint16);
	SETTING_METHOD("void WriteUint32(uint)", Setting_WriteUint32);

	/*
	!CompatMeta
	for     Meta
	with    bool get_Unstable()
	being   method
	of      Plugin
	declare deleted
	reason  Openplanet's plugin service marks plugins as unstable, and TwinkieX has no plugin service, so this is always false
	since   v1.0.0
	!CompatMeta
	*/
	PLUGIN_METHOD("bool get_Unstable() property", Plugin_GetUnstable);

	/*
	!CompatMeta
	for     Meta
	with    UnloadedPluginInfo()
	with    UnloadedPluginInfo(const Meta::UnloadedPluginInfo&in)
	with    ~UnloadedPluginInfo()
	being   behavior
	of      UnloadedPluginInfo
	declare full
	since   v1.0.0
	!CompatMeta
	*/
	UNLOADEDPLUGININFO_BEHAVIOUR(asBEHAVE_CONSTRUCT, "void f()", UnloadedPluginInfo_Construct);
	UNLOADEDPLUGININFO_BEHAVIOUR(asBEHAVE_CONSTRUCT, "void f(const Meta::UnloadedPluginInfo&in)", UnloadedPluginInfo_ConstructCopy);
	UNLOADEDPLUGININFO_BEHAVIOUR(asBEHAVE_DESTRUCT, "void f()", UnloadedPluginInfo_Destruct);
	UNLOADEDPLUGININFO_METHOD("Meta::UnloadedPluginInfo& opAssign(const Meta::UnloadedPluginInfo&in)", UnloadedPluginInfo_Assign);

	/*
	!CompatMeta
	for     Meta
	with    string Path
	with    string ID
	with    Meta::PluginSource Source
	with    Meta::PluginType Type
	being   prop
	of      UnloadedPluginInfo
	declare full
	since   v1.0.0
	!CompatMeta
	*/
	UNLOADEDPLUGININFO_PROP("string Path", asOFFSET(UnloadedPluginInfo, Path));
	UNLOADEDPLUGININFO_PROP("string ID", asOFFSET(UnloadedPluginInfo, ID));
	UNLOADEDPLUGININFO_PROP("Meta::PluginSource Source", asOFFSET(UnloadedPluginInfo, Source));
	UNLOADEDPLUGININFO_PROP("Meta::PluginType Type", asOFFSET(UnloadedPluginInfo, Type));

	/*
	!CompatMeta
	for     Meta
	with    UnloadedPluginInfo[]@ UnloadedPlugins()
	being   function
	declare full
	since   v1.0.0
	!CompatMeta
	*/
	META_FN("UnloadedPluginInfo[]@ UnloadedPlugins()", UnloadedPlugins);

	/*
	!CompatMeta
	for     Meta
	with    string OpenplanetVersion()
	with    string OpenplanetVersionDate()
	with    string OpenplanetVersionGitCommit()
	with    string OpenplanetVersionGitBranch()
	with    string OpenplanetBuildInfo()
	with    string OpenplanetInternalID()
	being   function
	declare full
	since   v1.0.0
	!CompatMeta
	*/
	static std::string OpenplanetVersion() { return OPENPLANET_VERSION; }
	META_FN("string OpenplanetVersion()", OpenplanetVersion);

	static std::string OpenplanetVersionDate() { return OPENPLANET_VERSION_DATE; }
	META_FN("string OpenplanetVersionDate()", OpenplanetVersionDate);

	static std::string OpenplanetVersionGitCommit() { return OPENPLANET_VERSION_GIT_COMMIT; }
	META_FN("string OpenplanetVersionGitCommit()", OpenplanetVersionGitCommit);

	static std::string OpenplanetVersionGitBranch() { return OPENPLANET_VERSION_GIT_BRANCH; }
	META_FN("string OpenplanetVersionGitBranch()", OpenplanetVersionGitBranch);

	static std::string OpenplanetBuildInfo() { return OPENPLANET_BUILD_INFO; }
	META_FN("string OpenplanetBuildInfo()", OpenplanetBuildInfo);

	static std::string OpenplanetInternalID() { return OPENPLANET_VERSION_GIT_COMMIT; }
	META_FN("string OpenplanetInternalID()", OpenplanetInternalID);

	/*
	!CompatMeta
	for     Meta
	with    bool IsSchoolModeWhitelisted()
	with    string UrlProtocol()
	with    string FromUrlProtocol(const string&in path)
	with    string FromPluginUrlProtocol(const string&in path = "")
	with    void Terminate()
	with    void ReloadPlugin(Plugin@ plugin)
	with    Plugin@ LoadPlugin(const string&in path, PluginSource source, PluginType type)
	with    void ResetOverlayStyle()
	being   function
	declare full
	since   v1.0.0
	!CompatMeta
	*/
	static bool IsSchoolModeWhitelisted() { return false; }
	META_FN("bool IsSchoolModeWhitelisted()", IsSchoolModeWhitelisted);

	static std::string UrlProtocol()
	{
#ifdef X64
		return "trackmania";
#else
		return IsGame(EGame::TrackmaniaUnited) ? "tmtp" : "";
#endif
	}
	META_FN("string UrlProtocol()", UrlProtocol);

	static std::string FromUrlProtocol(const std::string& Path)
	{
		std::string Protocol = UrlProtocol();
		return Protocol.empty() ? std::string() : Protocol + "://" + Path;
	}
	META_FN("string FromUrlProtocol(const string&in path)", FromUrlProtocol);

	static std::string FromPluginUrlProtocol(const std::string& Path)
	{
		Script* Plugin = Gecko::CallingScript();
		std::string Id = Plugin ? ToStr(Plugin->Id) : std::string();
		return FromUrlProtocol(Path.empty() ? Id : Id + "/" + Path);
	}
	META_FN("string FromPluginUrlProtocol(const string&in path = \"\")", FromPluginUrlProtocol);

	static void Terminate()
	{
		Gecko::SaveSettingsOnExit("Meta::Terminate was called");
		TerminateProcess(GetCurrentProcess(), 0);
	}
	META_FN("void Terminate()", Terminate);

	static void ReloadPlugin(Script* Plugin)
	{
		if (not Plugin or not TheScriptManager)
		{
			if (auto Ctx = asGetActiveContext()) Ctx->SetException("Can't reload a null plugin");
			return;
		}
		TheScriptManager->PendingReloads.push_back(Plugin->Id);
	}
	META_FN("void ReloadPlugin(Plugin@ plugin)", ReloadPlugin);

	static void ResetOverlayStyle()
	{
		if (not ::ImGui::GetCurrentContext()) return;
		::ImGui::GetStyle() = ImGuiStyle();
		::ImGui::StyleColorsDark();
	}
	META_FN("void ResetOverlayStyle()", ResetOverlayStyle);

	/*
	!CompatMeta
	for     Meta
	with    void LoadOverlayStyle(const string&in path)
	with    void ReloadOverlayStyle()
	being   function
	declare full
	since   v1.0.0
	!CompatMeta
	*/
	enum class StyleFieldKind
	{
		Float,
		Vec2,
		Dir,
		Bool,
		Int,
	};

	struct OverlayStyleField
	{
		const char* Name;
		size_t Offset;
		StyleFieldKind Kind;
	};

#define STYLE_FIELD(Name_, Kind_) { #Name_, offsetof(ImGuiStyle, Name_), StyleFieldKind::Kind_ }
	static const OverlayStyleField s_OverlayStyleFields[] =
	{
		STYLE_FIELD(FontSizeBase, Float),
		STYLE_FIELD(FontScaleMain, Float),
		STYLE_FIELD(Alpha, Float),
		STYLE_FIELD(DisabledAlpha, Float),
		STYLE_FIELD(WindowPadding, Vec2),
		STYLE_FIELD(WindowRounding, Float),
		STYLE_FIELD(WindowBorderSize, Float),
		STYLE_FIELD(WindowBorderHoverPadding, Float),
		STYLE_FIELD(WindowMinSize, Vec2),
		STYLE_FIELD(WindowTitleAlign, Vec2),
		STYLE_FIELD(WindowMenuButtonPosition, Dir),
		STYLE_FIELD(ChildRounding, Float),
		STYLE_FIELD(ChildBorderSize, Float),
		STYLE_FIELD(PopupRounding, Float),
		STYLE_FIELD(PopupBorderSize, Float),
		STYLE_FIELD(FramePadding, Vec2),
		STYLE_FIELD(FrameRounding, Float),
		STYLE_FIELD(FrameBorderSize, Float),
		STYLE_FIELD(ItemSpacing, Vec2),
		STYLE_FIELD(ItemInnerSpacing, Vec2),
		STYLE_FIELD(CellPadding, Vec2),
		STYLE_FIELD(TouchExtraPadding, Vec2),
		STYLE_FIELD(IndentSpacing, Float),
		STYLE_FIELD(ColumnsMinSpacing, Float),
		STYLE_FIELD(ScrollbarSize, Float),
		STYLE_FIELD(ScrollbarRounding, Float),
		STYLE_FIELD(ScrollbarPadding, Float),
		STYLE_FIELD(GrabMinSize, Float),
		STYLE_FIELD(GrabRounding, Float),
		STYLE_FIELD(LogSliderDeadzone, Float),
		STYLE_FIELD(ImageBorderSize, Float),
		STYLE_FIELD(TabRounding, Float),
		STYLE_FIELD(TabBorderSize, Float),
		STYLE_FIELD(TabMinWidthBase, Float),
		STYLE_FIELD(TabMinWidthShrink, Float),
		STYLE_FIELD(TabCloseButtonMinWidthSelected, Float),
		STYLE_FIELD(TabCloseButtonMinWidthUnselected, Float),
		STYLE_FIELD(TabBarBorderSize, Float),
		STYLE_FIELD(TabBarOverlineSize, Float),
		STYLE_FIELD(TableAngledHeadersAngle, Float),
		STYLE_FIELD(TableAngledHeadersTextAlign, Vec2),
		STYLE_FIELD(TreeLinesFlags, Int),
		STYLE_FIELD(TreeLinesSize, Float),
		STYLE_FIELD(TreeLinesRounding, Float),
		STYLE_FIELD(ColorButtonPosition, Dir),
		STYLE_FIELD(ButtonTextAlign, Vec2),
		STYLE_FIELD(SelectableTextAlign, Vec2),
		STYLE_FIELD(SeparatorTextBorderSize, Float),
		STYLE_FIELD(SeparatorTextAlign, Vec2),
		STYLE_FIELD(SeparatorTextPadding, Vec2),
		STYLE_FIELD(DisplayWindowPadding, Vec2),
		STYLE_FIELD(DisplaySafeAreaPadding, Vec2),
		STYLE_FIELD(DockingNodeHasCloseButton, Bool),
		STYLE_FIELD(DockingSeparatorSize, Float),
		STYLE_FIELD(MouseCursorScale, Float),
		STYLE_FIELD(AntiAliasedLines, Bool),
		STYLE_FIELD(AntiAliasedLinesUseTex, Bool),
		STYLE_FIELD(AntiAliasedFill, Bool),
		STYLE_FIELD(CurveTessellationTol, Float),
		STYLE_FIELD(CircleTessellationMaxError, Float),
		STYLE_FIELD(HoverStationaryDelay, Float),
		STYLE_FIELD(HoverDelayShort, Float),
		STYLE_FIELD(HoverDelayNormal, Float),
		STYLE_FIELD(HoverFlagsForTooltipMouse, Int),
		STYLE_FIELD(HoverFlagsForTooltipNav, Int),
	};
#undef STYLE_FIELD

	static std::filesystem::path s_OverlayStylePath;
	static std::vector<uint8_t> s_OverlayStyleData;
	static std::string s_OverlayStyleName;

	static bool SameName(std::string_view A, std::string_view B)
	{
		return A.size() == B.size() and std::equal(A.begin(), A.end(), B.begin(), [](char X, char Y) { return tolower((unsigned char)X) == tolower((unsigned char)Y); });
	}

	static bool ReadStyleColor(const toml::node& Value, ImVec4& Out)
	{
		if (auto Text = Value.value<std::string>())
		{
			std::string Hex = *Text;
			if (!Hex.empty() and Hex[0] == '#') Hex.erase(0, 1);
			if (Hex.size() != 6 and Hex.size() != 8) return false;
			uint32_t Packed = 0;
			auto [End, Error] = std::from_chars(Hex.data(), Hex.data() + Hex.size(), Packed, 16);
			if (Error != std::errc() or End != Hex.data() + Hex.size()) return false;
			if (Hex.size() == 6) Packed = (Packed << 8) | 0xFF;
			Out = ImVec4((float)((Packed >> 24) & 0xFF) / 255.0f, (float)((Packed >> 16) & 0xFF) / 255.0f, (float)((Packed >> 8) & 0xFF) / 255.0f, (float)(Packed & 0xFF) / 255.0f);
			return true;
		}

		const toml::array* Array = Value.as_array();
		if (!Array or Array->size() < 3 or Array->size() > 4) return false;
		float Parts[4] = { 0, 0, 0, 1 };
		bool Bytes = false;
		for (size_t Idx = 0; Idx < Array->size(); Idx++)
		{
			auto Part = (*Array)[Idx].value<double>();
			if (!Part) return false;
			Parts[Idx] = (float)*Part;
			if (*Part > 1.0) Bytes = true;
		}
		if (Bytes) for (float& Part : Parts) Part /= 255.0f;
		if (Bytes and Array->size() == 3) Parts[3] = 1.0f;
		Out = ImVec4(Parts[0], Parts[1], Parts[2], Parts[3]);
		return true;
	}

	static bool ReadStyleDir(const toml::node& Value, int& Out)
	{
		if (auto Number = Value.value<int64_t>())
		{
			Out = (int)*Number;
			return true;
		}
		auto Text = Value.value<std::string>();
		if (not Text) return false;
		static const std::pair<const char*, ImGuiDir> Dirs[] = { { "None", ImGuiDir_None }, { "Left", ImGuiDir_Left }, { "Right", ImGuiDir_Right }, { "Up", ImGuiDir_Up }, { "Down", ImGuiDir_Down } };
		for (const auto& [Name, Dir] : Dirs)
		{
			if (SameName(*Text, Name) or SameName(*Text, std::string("ImGuiDir_") + Name))
			{
				Out = Dir;
				return true;
			}
		}
		return false;
	}

	static void ApplyStyleValue(ImGuiStyle& Style, std::string_view Key, const toml::node& Value)
	{
		for (const OverlayStyleField& Field : s_OverlayStyleFields)
		{
			if (!SameName(Key, Field.Name)) continue;
			void* Target = (uint8_t*)&Style + Field.Offset;
			switch (Field.Kind)
			{
			case StyleFieldKind::Float:
				if (auto Number = Value.value<double>()) *(float*)Target = (float)*Number;
				break;
			case StyleFieldKind::Vec2:
				if (const toml::array* Array = Value.as_array(); Array and Array->size() == 2)
				{
					for (size_t Idx = 0; Idx < 2; Idx++)
					{
						if (auto Number = (*Array)[Idx].value<double>()) ((float*)Target)[Idx] = (float)*Number;
					}
				}
				else if (const toml::table* Table = Value.as_table())
				{
					const toml::node* X = Table->get("x");
					const toml::node* Y = Table->get("y");
					if (auto Number = X ? X->value<double>() : std::nullopt) ((float*)Target)[0] = (float)*Number;
					if (auto Number = Y ? Y->value<double>() : std::nullopt) ((float*)Target)[1] = (float)*Number;
				}
				break;
			case StyleFieldKind::Dir:
			{
				int Dir = 0;
				if (ReadStyleDir(Value, Dir)) *(ImGuiDir*)Target = (ImGuiDir)Dir;
				break;
			}
			case StyleFieldKind::Bool:
				if (auto Flag = Value.value<bool>()) *(bool*)Target = *Flag;
				else if (auto Number = Value.value<int64_t>()) *(bool*)Target = *Number != 0;
				break;
			case StyleFieldKind::Int:
				if (auto Number = Value.value<int64_t>()) *(int*)Target = (int)*Number;
				break;
			}
			return;
		}

		for (int Col = 0; Col < ImGuiCol_COUNT; Col++)
		{
			if (!SameName(Key, ::ImGui::GetStyleColorName(Col)) and !SameName(Key, std::string("ImGuiCol_") + ::ImGui::GetStyleColorName(Col))) continue;
			ReadStyleColor(Value, Style.Colors[Col]);
			return;
		}
	}

	static void ApplyStyleTable(ImGuiStyle& Style, const toml::table& Table)
	{
		for (const auto& [Key, Value] : Table)
		{
			const toml::table* Inner = Value.as_table();
			bool IsVec2 = Inner and Inner->size() == 2 and Inner->contains("x") and Inner->contains("y");
			if (Inner and not IsVec2) ApplyStyleTable(Style, *Inner);
			else ApplyStyleValue(Style, Key.str(), Value);
		}
	}

	static void ApplyOverlayStyle()
	{
		if (not ::ImGui::GetCurrentContext()) return;

		std::vector<uint8_t> Data = s_OverlayStyleData;
		if (!s_OverlayStylePath.empty())
		{
			std::ifstream File(s_OverlayStylePath, std::ios::binary);
			if (!File)
			{
				LoggertAngelscript.warn(std::u8string((const char8_t*)std::format("Overlay style \"{}\" was not found", s_OverlayStyleName).c_str()));
				return;
			}
			Data.assign(std::istreambuf_iterator<char>(File), std::istreambuf_iterator<char>());
		}

		toml::table Root;
		try
		{
			Root = toml::parse(std::string_view((const char*)Data.data(), Data.size()));
		}
		catch (const toml::parse_error& Failure)
		{
			LoggertAngelscript.warn(std::u8string((const char8_t*)std::format("Overlay style \"{}\" couldn't be read: {}", s_OverlayStyleName, Failure.description()).c_str()));
			return;
		}

		ResetOverlayStyle();
		ApplyStyleTable(::ImGui::GetStyle(), Root);
	}

	static void LoadOverlayStyle(const std::string& Path)
	{
		std::filesystem::path Wanted = std::filesystem::path(std::u8string((const char8_t*)Path.data(), Path.size())).lexically_normal();
		s_OverlayStyleName = Path;
		s_OverlayStylePath.clear();
		s_OverlayStyleData.clear();

		std::error_code Error;
		Script* Plugin = Gecko::CallingScript();
		if (Wanted.is_absolute()) s_OverlayStylePath = Wanted;
		else if (Plugin and std::filesystem::is_directory(Plugin->ScriptPath, Error)) s_OverlayStylePath = Plugin->ScriptPath / Wanted;
		else if (not Gecko::ReadScriptFile(Wanted, s_OverlayStyleData))
		{
			LoggertAngelscript.warn(std::u8string((const char8_t*)std::format("Overlay style \"{}\" was not found", Path).c_str()));
			return;
		}

		ApplyOverlayStyle();
	}
	META_FN("void LoadOverlayStyle(const string&in path)", LoadOverlayStyle);

	static void ReloadOverlayStyle()
	{
		if (s_OverlayStylePath.empty() and s_OverlayStyleData.empty())
		{
			if (not TheScriptManager) return;
			std::filesystem::path Default = TheScriptManager->ApplicationScriptsPath.parent_path() / "DefaultStyle.toml";
			std::error_code Error;
			if (not std::filesystem::is_regular_file(Default, Error)) return;
			s_OverlayStylePath = Default;
			s_OverlayStyleName = (const char*)Default.u8string().c_str();
		}
		ApplyOverlayStyle();
	}
	META_FN("void ReloadOverlayStyle()", ReloadOverlayStyle);

	void UseOverlayStyle(const std::filesystem::path& Path)
	{
		s_OverlayStylePath = Path;
		s_OverlayStyleData.clear();
		s_OverlayStyleName = (const char*)Path.u8string().c_str();
		if (not Path.empty())
		{
			ApplyOverlayStyle();
			return;
		}
		ReloadOverlayStyle();
		if (s_OverlayStylePath.empty()) ResetOverlayStyle();
	}

	/*
	!CompatMeta
	for     Meta
	with    void UnloadPlugin(Plugin@ plugin)
	being   function
	declare full
	since   v1.0.0
	!CompatMeta
	*/
	static Script* LoadPlugin(const std::string& Path, PluginSource Source, PluginType Type)
	{
		if (not TheScriptManager or Type == PluginType::Legacy) return nullptr;
		bool FromApplicationFolder = Source == PluginSource::ApplicationFolder;
		std::filesystem::path File(std::u8string((const char8_t*)Path.data(), Path.size()));
		if (File.is_relative()) File = (FromApplicationFolder ? TheScriptManager->ApplicationScriptsPath : TheScriptManager->UserScriptsPath) / File;
		return TheScriptManager->LoadPlugin(File, FromApplicationFolder);
	}
	META_FN("Plugin@ LoadPlugin(const string&in path, PluginSource source, PluginType type)", LoadPlugin);

	static uint64_t PluginIdHash(const std::string& Id)
	{
		constexpr uint64_t Mul = 0xC6A4A7935BD1E995ull;
		constexpr int Shift = 47;
		uint64_t Hash = 0x2F97BC371E161991ull ^ ((uint64_t)Id.size() * Mul);

		size_t Blocks = Id.size() / 8;
		for (size_t Idx = 0; Idx < Blocks; Idx++)
		{
			uint64_t Key = 0;
			memcpy(&Key, Id.data() + Idx * 8, 8);
			Key *= Mul;
			Key ^= Key >> Shift;
			Key *= Mul;
			Hash ^= Key;
			Hash *= Mul;
		}

		size_t Rest = Id.size() & 7;
		if (Rest)
		{
			for (size_t Idx = Rest; Idx > 0; Idx--) Hash ^= (uint64_t)(uint8_t)Id[Blocks * 8 + Idx - 1] << (8 * (Idx - 1));
			Hash *= Mul;
		}

		Hash ^= Hash >> Shift;
		Hash *= Mul;
		Hash ^= Hash >> Shift;
		return Hash;
	}

	static bool Contains(const std::vector<std::string>& Ids, const std::string& Id)
	{
		return std::find(Ids.begin(), Ids.end(), Id) != Ids.end();
	}

	static void ThrowApplicationException()
	{
		if (asIScriptContext* Ctx = asGetActiveContext()) Ctx->SetException("Caught an exception from the application");
	}

	static bool CheckIndexPlugin(Script* Plugin)
	{
		if (Plugin) return true;
		if (asIScriptContext* Ctx = asGetActiveContext()) Ctx->SetException("Null plugin passed");
		return false;
	}

	static bool AddToIndex(PluginIndex* Index, Script* Plugin)
	{
		std::string Id = ToStr(Plugin->Id);
		auto [It, Inserted] = Index->Entries.try_emplace(PluginIdHash(Id));
		if (!Inserted) return false;

		PluginIndex::Entry& Entry = It->second;
		Entry.Item = { Id, Plugin_GetSourcePath(Plugin), TypeOf(*Plugin), SourceOf(*Plugin) };
		Entry.Dependencies = Plugin->Manifest.Dependencies;
		Entry.Dependencies.insert(Entry.Dependencies.end(), Plugin->Manifest.OptionalDependencies.begin(), Plugin->Manifest.OptionalDependencies.end());
		Entry.Blocks = Plugin->Manifest.Blocks;
		return true;
	}

	static void AddTreeToIndex(PluginIndex* Index, Script* Plugin)
	{
		if (!AddToIndex(Index, Plugin) or !TheScriptManager) return;

		std::string Id = ToStr(Plugin->Id);
		for (Script& Other : TheScriptManager->AllScripts())
		{
			if (&Other == Plugin or !IsLoaded(Other)) continue;
			if (Contains(Other.Manifest.Dependencies, Id) or Contains(Other.Manifest.OptionalDependencies, Id)) AddTreeToIndex(Index, &Other);
		}
	}

	/*
	!CompatMeta
	for     Meta
	with    Meta::PluginIndex@ PluginIndex()
	with    void $beh5()
	with    void $beh6()
	being   behavior
	of      PluginIndex
	declare full
	since   v1.0.0
	!CompatMeta
	*/
	static PluginIndex* PluginIndex_Factory() { return new PluginIndex(); }
	GECKO_EXPORT_BEHAVIOUR(s_Exports, "Meta", "PluginIndex", asBEHAVE_FACTORY, "PluginIndex@ f()", asFUNCTION(PluginIndex_Factory), asCALL_CDECL);
	GECKO_EXPORT_BEHAVIOUR(s_Exports, "Meta", "PluginIndex", asBEHAVE_ADDREF, "void f()", asMETHOD(PluginIndex, AddRef), asCALL_THISCALL);
	GECKO_EXPORT_BEHAVIOUR(s_Exports, "Meta", "PluginIndex", asBEHAVE_RELEASE, "void f()", asMETHOD(PluginIndex, Release), asCALL_THISCALL);

	/*
	!CompatMeta
	for     Meta
	with    void AddTree(Meta::Plugin@ plugin)
	with    void Add(Meta::Plugin@ plugin)
	with    void Remove(const string&in id)
	with    void RemoveBlocked()
	with    Meta::PluginIndexItem[]@ TopologicalSort()
	being   method
	of      PluginIndex
	declare full
	since   v1.0.0
	!CompatMeta
	*/
	static void PluginIndex_AddTree(Script* Plugin, PluginIndex* Self)
	{
		if (CheckIndexPlugin(Plugin)) AddTreeToIndex(Self, Plugin);
	}
	INDEX_METHOD("void AddTree(Plugin@ plugin)", PluginIndex_AddTree);

	static void PluginIndex_Add(Script* Plugin, PluginIndex* Self)
	{
		if (CheckIndexPlugin(Plugin)) AddToIndex(Self, Plugin);
	}
	INDEX_METHOD("void Add(Plugin@ plugin)", PluginIndex_Add);

	static void PluginIndex_Remove(const std::string& Id, PluginIndex* Self)
	{
		if (!Self->Entries.erase(PluginIdHash(Id))) ThrowApplicationException();
	}
	INDEX_METHOD("void Remove(const string&in id)", PluginIndex_Remove);

	static void PluginIndex_RemoveBlocked(PluginIndex* Self)
	{
		std::vector<std::string> Blocked;
		for (const auto& [Hash, Entry] : Self->Entries) Blocked.insert(Blocked.end(), Entry.Blocks.begin(), Entry.Blocks.end());

		for (const std::string& Id : Blocked)
		{
			if (!Self->Entries.erase(PluginIdHash(Id))) continue;
			LoggertAngelscript.warn(std::u8string((const char8_t*)std::format("Removing blocked ID \"{}\" from plugin index", Id).c_str()));
		}
	}
	INDEX_METHOD("void RemoveBlocked()", PluginIndex_RemoveBlocked);

	struct IndexSort
	{
		PluginIndex* Index;
		std::set<uint64_t> Visited;
		std::set<uint64_t> Visiting;
		std::vector<const PluginIndexItem*> Sorted;
		bool Cyclic = false;

		void Visit(const std::string& Id)
		{
			uint64_t Hash = PluginIdHash(Id);
			Visiting.insert(Hash);
			Visited.insert(Hash);

			auto It = Index->Entries.find(Hash);
			if (It != Index->Entries.end())
			{
				for (const std::string& Dependency : It->second.Dependencies)
				{
					uint64_t DependencyHash = PluginIdHash(Dependency);
					if (Visiting.contains(DependencyHash))
					{
						LoggertAngelscript.warn(std::u8string((const char8_t*)std::format("Plugin dependency \"{}\" on plugin \"{}\" is cyclic!", Dependency, Id).c_str()));
						Cyclic = true;
						return;
					}
					if (!Visited.contains(DependencyHash)) Visit(Dependency);
					if (Cyclic) return;
				}
				Sorted.push_back(&It->second.Item);
			}

			Visiting.erase(Hash);
		}
	};

	static std::optional<std::vector<PluginIndexItem>> SortIndex(PluginIndex* Self)
	{
		IndexSort Sort{ Self };
		for (const auto& [Hash, Entry] : Self->Entries)
		{
			if (Sort.Visited.contains(Hash)) continue;
			Sort.Visit(Entry.Item.ID);
			if (Sort.Cyclic) return std::nullopt;
		}

		std::vector<PluginIndexItem> Items;
		for (const PluginIndexItem* Item : Sort.Sorted) Items.push_back(*Item);
		return Items;
	}

	static CScriptArray* PluginIndex_TopologicalSort(PluginIndex* Self)
	{
		CScriptArray* Array = CScriptArray::Create(s_Engine->GetTypeInfoByDecl("array<Meta::PluginIndexItem>"));

		std::optional<std::vector<PluginIndexItem>> Items = SortIndex(Self);
		if (not Items)
		{
			ThrowApplicationException();
			return Array;
		}

		for (PluginIndexItem& Item : *Items) Array->InsertLast(&Item);
		return Array;
	}

	/*
	!CompatMeta
	for     Meta
	with    ~PluginIndexItem()
	with    PluginIndexItem()
	with    PluginIndexItem(const Meta::PluginIndexItem&in)
	being   behavior
	of      PluginIndexItem
	declare full
	since   v1.0.0
	!CompatMeta
	*/
	static void PluginIndexItem_Construct(PluginIndexItem* Self) { new (Self) PluginIndexItem(); }
	static void PluginIndexItem_ConstructCopy(const PluginIndexItem& Other, PluginIndexItem* Self) { new (Self) PluginIndexItem(Other); }
	static void PluginIndexItem_Destruct(PluginIndexItem* Self) { Self->~PluginIndexItem(); }
	static PluginIndexItem& PluginIndexItem_Assign(const PluginIndexItem& Other, PluginIndexItem* Self) { return *Self = Other; }
	INDEXITEM_BEHAVIOUR(asBEHAVE_CONSTRUCT, "void f()", PluginIndexItem_Construct);
	INDEXITEM_BEHAVIOUR(asBEHAVE_CONSTRUCT, "void f(const Meta::PluginIndexItem&in)", PluginIndexItem_ConstructCopy);
	INDEXITEM_BEHAVIOUR(asBEHAVE_DESTRUCT, "void f()", PluginIndexItem_Destruct);
	INDEX_METHOD("PluginIndexItem[]@ TopologicalSort()", PluginIndex_TopologicalSort);

	/*
	!CompatMeta
	for     Meta
	with    Meta::PluginIndexItem& opAssign(const Meta::PluginIndexItem&in)
	with    string get_ID()
	with    string get_Path()
	with    Meta::PluginType get_Type()
	with    Meta::PluginSource get_Source()
	being   method
	of      PluginIndexItem
	declare full
	since   v1.0.0
	!CompatMeta
	*/
	INDEXITEM_METHOD("Meta::PluginIndexItem& opAssign(const Meta::PluginIndexItem&in)", PluginIndexItem_Assign);

	static std::string PluginIndexItem_GetID(const PluginIndexItem* Self) { return Self->ID; }
	INDEXITEM_METHOD("string get_ID() const property", PluginIndexItem_GetID);

	static std::string PluginIndexItem_GetPath(const PluginIndexItem* Self) { return Self->Path; }
	INDEXITEM_METHOD("string get_Path() const property", PluginIndexItem_GetPath);

	static PluginType PluginIndexItem_GetType(const PluginIndexItem* Self) { return Self->Type; }
	INDEXITEM_METHOD("Meta::PluginType get_Type() const property", PluginIndexItem_GetType);

	static PluginSource PluginIndexItem_GetSource(const PluginIndexItem* Self) { return Self->Source; }
	INDEXITEM_METHOD("Meta::PluginSource get_Source() const property", PluginIndexItem_GetSource);

	static void UnloadPlugin(Script* Plugin)
	{
		if (not Plugin or not TheScriptManager)
		{
			if (auto Ctx = asGetActiveContext()) Ctx->SetException("Can't unload a null plugin");
			return;
		}
		TheScriptManager->PendingUnloads.push_back(Plugin->Id);
	}
	META_FN("void UnloadPlugin(Plugin@ plugin)", UnloadPlugin);

	enum class TextEditorType : int { None = 0, NotepadPlusPlus = 1, SublimeText = 2, VSCode = 3, VSCodium = 4, Vim = 5, Neovim = 6, Helix = 7 };

	/*
	!CompatMeta
	for     Meta
	with    TextEditorType
	being   enum
	declare full
	since   v1.0.0
	!CompatMeta
	*/

	/*
	!CompatMeta
	for     Meta
	with    TextEditorType GetPreferredTextEditor()
	with    void OpenTextEditor(const string&in path, int line = 0)
	being   function
	declare full
	since   v1.0.0
	!CompatMeta
	*/
	static int GetPreferredTextEditor()
	{
		int64_t Editor = gTwinkie.PreferredTextEditor;
		return Editor >= (int64_t)TextEditorType::None and Editor <= (int64_t)TextEditorType::Helix ? (int)Editor : (int)TextEditorType::None;
	}
	META_FN("TextEditorType GetPreferredTextEditor()", GetPreferredTextEditor);

	static bool LaunchProgram(const wchar_t* Program, const std::wstring& Arguments, int Show = SW_SHOWNORMAL)
	{
		return (INT_PTR)ShellExecuteW(nullptr, L"open", Program, Arguments.c_str(), nullptr, Show) > 32;
	}

	static bool LaunchCommandLine(const std::wstring& CommandLine)
	{
		return LaunchProgram(L"cmd.exe", L"/c " + CommandLine, SW_HIDE);
	}

	static bool OpenInEditor(TextEditorType Editor, const std::filesystem::path& Target, bool IsFolder, int Line)
	{
		std::wstring Quoted = L"\"" + Target.wstring() + L"\"";
		std::wstring WithLine = L"\"" + Target.wstring() + (not IsFolder and Line > 0 ? L":" + std::to_wstring(Line) : L"") + L"\"";
		bool HasLine = not IsFolder and Line > 0;

		switch (Editor)
		{
		case TextEditorType::NotepadPlusPlus:
			return LaunchProgram(L"notepad++.exe", IsFolder ? L"-openFoldersAsWorkspace " + Quoted : (HasLine ? L"-n" + std::to_wstring(Line) + L" " : L"") + Quoted);
		case TextEditorType::SublimeText:
			return LaunchProgram(L"sublime_text.exe", WithLine) or LaunchCommandLine(L"subl " + WithLine);
		case TextEditorType::VSCode:
			return LaunchCommandLine(L"code " + (HasLine ? L"-g " + WithLine : Quoted));
		case TextEditorType::VSCodium:
			return LaunchCommandLine(L"codium " + (HasLine ? L"-g " + WithLine : Quoted));
		case TextEditorType::Vim:
			return LaunchProgram(L"vim.exe", (HasLine ? L"+" + std::to_wstring(Line) + L" " : L"") + Quoted);
		case TextEditorType::Neovim:
			return LaunchProgram(L"nvim.exe", (HasLine ? L"+" + std::to_wstring(Line) + L" " : L"") + Quoted);
		case TextEditorType::Helix:
			return LaunchProgram(L"hx.exe", WithLine);
		case TextEditorType::None:
			break;
		}
		return false;
	}

	static void OpenTextEditor(const std::string& Path, int Line)
	{
		std::filesystem::path Target((const char8_t*)Path.c_str());
		std::error_code Error;
		bool IsFolder = std::filesystem::is_directory(Target, Error);
		if (not IsFolder and not std::filesystem::is_regular_file(Target, Error))
		{
			if (auto Ctx = asGetActiveContext()) Ctx->SetException(("There is nothing at " + Path).c_str());
			return;
		}

		if (OpenInEditor((TextEditorType)GetPreferredTextEditor(), Target, IsFolder, Line)) return;

		if (IsFolder)
		{
			LaunchProgram(Target.c_str(), L"");
			return;
		}
		if ((INT_PTR)ShellExecuteW(nullptr, L"edit", Target.c_str(), nullptr, nullptr, SW_SHOWNORMAL) <= 32)
		{
			LaunchProgram(L"notepad.exe", L"\"" + Target.wstring() + L"\"");
		}
	}
	META_FN("void OpenTextEditor(const string&in path, int line = 0)", OpenTextEditor);

	bool OpenInPreferredEditor(const std::filesystem::path& Target)
	{
		std::error_code Error;
		bool IsFolder = std::filesystem::is_directory(Target, Error);
		if (OpenInEditor((TextEditorType)GetPreferredTextEditor(), Target, IsFolder, 0)) return true;
		if (IsFolder) return LaunchProgram(Target.c_str(), L"");
		return (INT_PTR)ShellExecuteW(nullptr, L"edit", Target.c_str(), nullptr, nullptr, SW_SHOWNORMAL) > 32 or LaunchProgram(L"notepad.exe", L"\"" + Target.wstring() + L"\"");
	}

	void Registrar(asIScriptEngine* Engine)
	{
		s_Engine = Engine;

		Engine->SetDefaultNamespace("Meta");

		Engine->RegisterEnum("TextEditorType");
		Engine->RegisterEnumValue("TextEditorType", "None", (int)TextEditorType::None);
		Engine->RegisterEnumValue("TextEditorType", "NotepadPlusPlus", (int)TextEditorType::NotepadPlusPlus);
		Engine->RegisterEnumValue("TextEditorType", "SublimeText", (int)TextEditorType::SublimeText);
		Engine->RegisterEnumValue("TextEditorType", "VSCode", (int)TextEditorType::VSCode);
		Engine->RegisterEnumValue("TextEditorType", "VSCodium", (int)TextEditorType::VSCodium);
		Engine->RegisterEnumValue("TextEditorType", "Vim", (int)TextEditorType::Vim);
		Engine->RegisterEnumValue("TextEditorType", "Neovim", (int)TextEditorType::Neovim);
		Engine->RegisterEnumValue("TextEditorType", "Helix", (int)TextEditorType::Helix);

		Global::RegisterRunContexts(Engine);

		/*
		!CompatMeta
		for     Meta
		with    PluginType
		with    PluginSource
		being   enum
		declare full
		since   v1.0.0
		!CompatMeta
		*/
		Engine->RegisterEnum("PluginType");
		Engine->RegisterEnumValue("PluginType", "Unknown", (int)PluginType::Unknown);
		Engine->RegisterEnumValue("PluginType", "Legacy", (int)PluginType::Legacy);
		Engine->RegisterEnumValue("PluginType", "Folder", (int)PluginType::Folder);
		Engine->RegisterEnumValue("PluginType", "Zip", (int)PluginType::Zip);

		Engine->RegisterEnum("PluginSource");
		Engine->RegisterEnumValue("PluginSource", "Unknown", (int)PluginSource::Unknown);
		Engine->RegisterEnumValue("PluginSource", "ApplicationFolder", (int)PluginSource::ApplicationFolder);
		Engine->RegisterEnumValue("PluginSource", "UserFolder", (int)PluginSource::UserFolder);

		/*
		!CompatMeta
		for     Meta
		with    PluginSettingType
		being   enum
		declare full
		since   v1.0.0
		!CompatMeta
		*/
		Engine->RegisterEnum("PluginSettingType");
		Engine->RegisterEnumValue("PluginSettingType", "Unknown", (int)SettingType::Unknown);
		Engine->RegisterEnumValue("PluginSettingType", "Bool", (int)SettingType::Bool);
		Engine->RegisterEnumValue("PluginSettingType", "Enum", (int)SettingType::Enum);
		Engine->RegisterEnumValue("PluginSettingType", "Float", (int)SettingType::Float);
		Engine->RegisterEnumValue("PluginSettingType", "Double", (int)SettingType::Double);
		Engine->RegisterEnumValue("PluginSettingType", "Int8", (int)SettingType::Int8);
		Engine->RegisterEnumValue("PluginSettingType", "Int16", (int)SettingType::Int16);
		Engine->RegisterEnumValue("PluginSettingType", "Int32", (int)SettingType::Int32);
		Engine->RegisterEnumValue("PluginSettingType", "String", (int)SettingType::String);
		Engine->RegisterEnumValue("PluginSettingType", "Vec2", (int)SettingType::Vec2);
		Engine->RegisterEnumValue("PluginSettingType", "Vec3", (int)SettingType::Vec3);
		Engine->RegisterEnumValue("PluginSettingType", "Vec4", (int)SettingType::Vec4);
		Engine->RegisterEnumValue("PluginSettingType", "Uint8", (int)SettingType::Uint8);
		Engine->RegisterEnumValue("PluginSettingType", "Uint16", (int)SettingType::Uint16);
		Engine->RegisterEnumValue("PluginSettingType", "Uint32", (int)SettingType::Uint32);

		Engine->RegisterObjectType("Plugin", 0, asOBJ_REF | asOBJ_NOCOUNT);
		Engine->RegisterObjectType("PluginSetting", 0, asOBJ_REF | asOBJ_NOCOUNT);
		Engine->RegisterObjectType("UnloadedPluginInfo", sizeof(UnloadedPluginInfo), asOBJ_VALUE | asGetTypeTraits<UnloadedPluginInfo>());
		Engine->RegisterObjectType("PluginIndex", 0, asOBJ_REF);
		Engine->RegisterObjectType("PluginIndexItem", sizeof(PluginIndexItem), asOBJ_VALUE | asGetTypeTraits<PluginIndexItem>());
		Engine->SetDefaultNamespace("");

		RegisterAll(Engine, s_Exports);
	}
}

namespace TwinkieX::Meta
{
	namespace GM = Gecko::Exports::Meta;

	static_assert((int32_t)PluginSettingType::Quat == (int32_t)Gecko::SettingType::Quat);
	static_assert((int32_t)TextEditorType::Helix == (int32_t)GM::TextEditorType::Helix);

	static GM::PluginIndex* IndexOf(void* Impl)
	{
		return (GM::PluginIndex*)Impl;
	}

	static PluginIndexItem ToItem(const GM::PluginIndexItem& Item)
	{
		return { Item.ID, Item.Path, (PluginType)Item.Type, (PluginSource)Item.Source };
	}

	PluginIndex::PluginIndex() : Impl(new GM::PluginIndex()) {}
	PluginIndex::~PluginIndex() { IndexOf(Impl)->Release(); }
	void PluginIndex::AddTree(Plugin* Target) { if (Target) GM::AddTreeToIndex(IndexOf(Impl), Target); }
	void PluginIndex::Add(Plugin* Target) { if (Target) GM::AddToIndex(IndexOf(Impl), Target); }
	bool PluginIndex::Remove(const std::string& Id) { return IndexOf(Impl)->Entries.erase(GM::PluginIdHash(Id)) != 0; }
	void PluginIndex::RemoveBlocked() { GM::PluginIndex_RemoveBlocked(IndexOf(Impl)); }

	std::optional<std::vector<PluginIndexItem>> PluginIndex::TopologicalSort()
	{
		std::optional<std::vector<GM::PluginIndexItem>> Items = GM::SortIndex(IndexOf(Impl));
		if (not Items) return std::nullopt;
		std::vector<PluginIndexItem> Out;
		for (const GM::PluginIndexItem& Item : *Items) Out.push_back(ToItem(Item));
		return Out;
	}

	std::vector<Plugin*> AllPlugins() { return GM::LoadedPlugins(); }

	std::vector<UnloadedPluginInfo> UnloadedPlugins()
	{
		std::vector<UnloadedPluginInfo> Out;
		for (const GM::UnloadedPluginInfo& Info : GM::CollectUnloadedPlugins()) Out.push_back({ Info.Path, Info.ID, (PluginSource)Info.Source, (PluginType)Info.Type });
		return Out;
	}

	Plugin* GetPluginFromID(const std::string& Id) { return GM::GetPluginFromID(Id); }
	Plugin* GetPluginFromSiteID(int32_t SiteId) { return GM::GetPluginFromSiteID(SiteId); }
	bool IsDeveloperMode() { return GM::IsDeveloperMode(); }
	bool IsSchoolModeWhitelisted() { return GM::IsSchoolModeWhitelisted(); }

	std::string GetID(Plugin* Target) { return Target ? GM::Plugin_GetID(Target) : std::string(); }
	PluginType GetType(Plugin* Target) { return Target ? (PluginType)GM::Plugin_GetType(Target) : PluginType::Unknown; }
	std::string GetName(Plugin* Target) { return Target ? GM::Plugin_GetName(Target) : std::string(); }
	std::string GetAuthor(Plugin* Target) { return Target ? GM::Plugin_GetAuthor(Target) : std::string(); }
	std::string GetCategory(Plugin* Target) { return Target ? GM::Plugin_GetCategory(Target) : std::string(); }
	std::vector<std::string> GetBlocks(Plugin* Target) { return Target ? Target->Manifest.Blocks : std::vector<std::string>(); }
	std::vector<std::string> GetDependencies(Plugin* Target) { return Target ? Target->Manifest.Dependencies : std::vector<std::string>(); }
	std::vector<std::string> GetOptionalDependencies(Plugin* Target) { return Target ? Target->Manifest.OptionalDependencies : std::vector<std::string>(); }
	bool HasManifest(Plugin* Target) { return Target and GM::Plugin_GetHasManifest(Target); }
	int32_t GetSiteID(Plugin* Target) { return Target ? GM::Plugin_GetSiteID(Target) : 0; }
	std::string GetVersion(Plugin* Target) { return Target ? GM::Plugin_GetVersion(Target) : std::string(); }
	bool IsEssential(Plugin* Target) { return Target and GM::Plugin_GetEssential(Target); }
	std::string GetSourcePath(Plugin* Target) { return Target ? GM::Plugin_GetSourcePath(Target) : std::string(); }
	PluginSource GetSource(Plugin* Target) { return Target ? (PluginSource)GM::Plugin_GetSource(Target) : PluginSource::Unknown; }
	int32_t GetSignatureLevel(Plugin* Target) { return Target ? GM::Plugin_GetSignatureLevel(Target) : 0; }
	bool IsUnstable(Plugin* Target) { return Target and GM::Plugin_GetUnstable(Target); }
	bool IsEnabled(Plugin* Target) { return Target and GM::Plugin_GetEnabled(Target); }
	void SetEnabled(Plugin* Target, bool Enabled) { if (Target) GM::SetPluginEnabled(Target, Enabled); }
	void Enable(Plugin* Target) { SetEnabled(Target, true); }
	void Disable(Plugin* Target) { SetEnabled(Target, false); }
	bool IsFavorite(Plugin* Target) { return Target and GM::Plugin_GetFavorite(Target); }
	void SetFavorite(Plugin* Target, bool Favorite) { if (Target) GM::Plugin_SetFavorite(Favorite, Target); }

	std::vector<PluginSetting*> GetSettings(Plugin* Target)
	{
		std::vector<PluginSetting*> Out;
		if (not Target) return Out;
		for (const auto& Setting : Target->Settings) Out.push_back(Setting.get());
		return Out;
	}

	PluginSetting* GetSetting(Plugin* Target, const std::string& VarName) { return Target ? GM::Plugin_GetSetting(VarName, Target) : nullptr; }
	bool HasVisibleSettings(Plugin* Target) { return Target and GM::Plugin_HasVisibleSettings(Target); }

	void OpenSettings(Plugin* Target)
	{
		if (Target)
		{
			if (Gecko::TheScriptManager) Gecko::TheScriptManager->OpenSettings(Target);
			return;
		}
		if (IModule* Module = TwinkieX::CurrentModule()) TwinkieX::Settings::OpenSettings(*Module);
	}

	void SaveSettings() { GM::SaveSettings(); }
	Plugin* LoadPlugin(const std::string& Path, PluginSource Source, PluginType Type) { return GM::LoadPlugin(Path, (GM::PluginSource)Source, (GM::PluginType)Type); }
	void ReloadPlugin(Plugin* Target) { if (Target) GM::ReloadPlugin(Target); }
	void UnloadPlugin(Plugin* Target) { if (Target) GM::UnloadPlugin(Target); }

	std::string GetNamespace(PluginSetting* Setting) { return Setting ? Setting->Namespace : std::string(); }
	std::string GetVarName(PluginSetting* Setting) { return Setting ? Setting->VarName : std::string(); }
	std::string GetName(PluginSetting* Setting) { return Setting ? Setting->Name : std::string(); }
	PluginSettingType GetType(PluginSetting* Setting) { return Setting ? (PluginSettingType)Setting->Type : PluginSettingType::Unknown; }
	std::string GetTypeName(PluginSetting* Setting) { return Setting ? Setting->TypeName : std::string(); }
	std::string GetDescription(PluginSetting* Setting) { return Setting ? Setting->Description : std::string(); }
	std::string GetCategory(PluginSetting* Setting) { return Setting ? Setting->Category : std::string(); }
	bool IsVisible(PluginSetting* Setting) { return Setting and not Setting->Hidden; }

	void Reset(PluginSetting* Setting)
	{
		if (not Setting or Setting->IsDefault()) return;
		Setting->Reset();
		Gecko::NotifySettingChanged(*Setting);
	}

	void Render(PluginSetting* Setting)
	{
		if (Setting and ::ImGui::GetCurrentContext()) Gecko::RenderSetting(*Setting);
	}

	template <typename T>
	static T Read(PluginSetting* Setting, Gecko::SettingType Type)
	{
		T Value{};
		if (Setting and Setting->Type == Type and Setting->Address) std::memcpy(&Value, Setting->Address, sizeof(T));
		return Value;
	}

	template <typename T>
	static void Write(PluginSetting* Setting, Gecko::SettingType Type, const T& Value)
	{
		if (not Setting or Setting->Type != Type or not Setting->Address) return;
		std::memcpy(Setting->Address, &Value, sizeof(T));
		Gecko::NotifySettingChanged(*Setting);
	}

	bool ReadBool(PluginSetting* Setting) { return Read<bool>(Setting, Gecko::SettingType::Bool); }
	int32_t ReadEnum(PluginSetting* Setting) { return Read<int32_t>(Setting, Gecko::SettingType::Enum); }

	int32_t ReadEnum(PluginSetting* Setting, std::string& Name)
	{
		int32_t Value = ReadEnum(Setting);
		Name.clear();
		if (not Setting or Setting->Type != Gecko::SettingType::Enum) return Value;
		for (const auto& [OptionName, OptionValue] : Gecko::SettingEnumOptions(*Setting))
		{
			if (OptionValue == Value) Name = OptionName;
		}
		return Value;
	}

	float ReadFloat(PluginSetting* Setting) { return Read<float>(Setting, Gecko::SettingType::Float); }
	double ReadDouble(PluginSetting* Setting) { return Read<double>(Setting, Gecko::SettingType::Double); }
	int8_t ReadInt8(PluginSetting* Setting) { return Read<int8_t>(Setting, Gecko::SettingType::Int8); }
	int16_t ReadInt16(PluginSetting* Setting) { return Read<int16_t>(Setting, Gecko::SettingType::Int16); }
	int32_t ReadInt32(PluginSetting* Setting) { return Read<int32_t>(Setting, Gecko::SettingType::Int32); }
	uint8_t ReadUint8(PluginSetting* Setting) { return Read<uint8_t>(Setting, Gecko::SettingType::Uint8); }
	uint16_t ReadUint16(PluginSetting* Setting) { return Read<uint16_t>(Setting, Gecko::SettingType::Uint16); }
	uint32_t ReadUint32(PluginSetting* Setting) { return Read<uint32_t>(Setting, Gecko::SettingType::Uint32); }

	std::string ReadString(PluginSetting* Setting)
	{
		return Setting and Setting->Type == Gecko::SettingType::String and Setting->Address ? *(const std::string*)Setting->Address : std::string();
	}

	vec2 ReadVec2(PluginSetting* Setting) { return Read<vec2>(Setting, Gecko::SettingType::Vec2); }
	vec3 ReadVec3(PluginSetting* Setting) { return Read<vec3>(Setting, Gecko::SettingType::Vec3); }
	vec4 ReadVec4(PluginSetting* Setting) { return Read<vec4>(Setting, Gecko::SettingType::Vec4); }

	void WriteBool(PluginSetting* Setting, bool Value) { Write(Setting, Gecko::SettingType::Bool, Value); }
	void WriteEnum(PluginSetting* Setting, int32_t Value) { Write(Setting, Gecko::SettingType::Enum, Value); }
	void WriteFloat(PluginSetting* Setting, float Value) { Write(Setting, Gecko::SettingType::Float, Value); }
	void WriteDouble(PluginSetting* Setting, double Value) { Write(Setting, Gecko::SettingType::Double, Value); }
	void WriteInt8(PluginSetting* Setting, int8_t Value) { Write(Setting, Gecko::SettingType::Int8, Value); }
	void WriteInt16(PluginSetting* Setting, int16_t Value) { Write(Setting, Gecko::SettingType::Int16, Value); }
	void WriteInt32(PluginSetting* Setting, int32_t Value) { Write(Setting, Gecko::SettingType::Int32, Value); }
	void WriteUint8(PluginSetting* Setting, uint8_t Value) { Write(Setting, Gecko::SettingType::Uint8, Value); }
	void WriteUint16(PluginSetting* Setting, uint16_t Value) { Write(Setting, Gecko::SettingType::Uint16, Value); }
	void WriteUint32(PluginSetting* Setting, uint32_t Value) { Write(Setting, Gecko::SettingType::Uint32, Value); }

	void WriteString(PluginSetting* Setting, const std::string& Value)
	{
		if (not Setting or Setting->Type != Gecko::SettingType::String or not Setting->Address) return;
		*(std::string*)Setting->Address = Value;
		Gecko::NotifySettingChanged(*Setting);
	}

	void WriteVec2(PluginSetting* Setting, const vec2& Value) { Write(Setting, Gecko::SettingType::Vec2, Value); }
	void WriteVec3(PluginSetting* Setting, const vec3& Value) { Write(Setting, Gecko::SettingType::Vec3, Value); }
	void WriteVec4(PluginSetting* Setting, const vec4& Value) { Write(Setting, Gecko::SettingType::Vec4, Value); }

	std::string OpenplanetVersion() { return GM::OpenplanetVersion(); }
	std::string OpenplanetVersionDate() { return GM::OpenplanetVersionDate(); }
	std::string OpenplanetVersionGitCommit() { return GM::OpenplanetVersionGitCommit(); }
	std::string OpenplanetVersionGitBranch() { return GM::OpenplanetVersionGitBranch(); }
	std::string OpenplanetBuildInfo() { return GM::OpenplanetBuildInfo(); }
	std::string OpenplanetInternalID() { return GM::OpenplanetInternalID(); }

	std::string UrlProtocol() { return GM::UrlProtocol(); }
	std::string FromUrlProtocol(const std::string& Path) { return GM::FromUrlProtocol(Path); }

	std::string FromModuleUrlProtocol(const std::string& Path)
	{
		IModule* Module = TwinkieX::CurrentModule();
		std::string Id = Module ? Module->ID : std::string();
		return GM::FromUrlProtocol(Path.empty() ? Id : Id + "/" + Path);
	}

	void ResetOverlayStyle() { GM::ResetOverlayStyle(); }
	void LoadOverlayStyle(const std::string& Path) { GM::LoadOverlayStyle(Path); }
	void ReloadOverlayStyle() { GM::ReloadOverlayStyle(); }

	TextEditorType GetPreferredTextEditor() { return (TextEditorType)GM::GetPreferredTextEditor(); }
	void OpenTextEditor(const std::string& Path, int32_t Line) { GM::OpenTextEditor(Path, Line); }

	void Terminate() { GM::Terminate(); }
}
