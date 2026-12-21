#pragma once
#include <Utils/Offsets.h>
#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace Gecko
{
	class Script;
	struct PluginSetting;
}

namespace TwinkieX::Meta
{
	using Plugin = Gecko::Script;
	using PluginSetting = Gecko::PluginSetting;
	using vec2 = std::array<float, 2>;
	using vec3 = std::array<float, 3>;
	using vec4 = std::array<float, 4>;

	enum class PluginType : int32_t { Unknown, Legacy, Folder, Zip };
	enum class PluginSource : int32_t { Unknown, ApplicationFolder, UserFolder };
	enum class PluginSettingType : int32_t { Unknown, Bool, Enum, Float, Double, Int8, Int16, Int32, String, Vec2, Vec3, Vec4, Uint8, Uint16, Uint32, Int2, Int3, Nat2, Nat3, Quat };
	enum class TextEditorType : int32_t { None, NotepadPlusPlus, SublimeText, VSCode, VSCodium, Vim, Neovim, Helix };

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
	public:
		TWINKIEX_API PluginIndex();
		TWINKIEX_API ~PluginIndex();
		PluginIndex(const PluginIndex&) = delete;
		PluginIndex& operator=(const PluginIndex&) = delete;

		TWINKIEX_API void AddTree(Plugin* Target);
		TWINKIEX_API void Add(Plugin* Target);
		TWINKIEX_API bool Remove(const std::string& Id);
		TWINKIEX_API void RemoveBlocked();
		TWINKIEX_API std::optional<std::vector<PluginIndexItem>> TopologicalSort();

	private:
		void* Impl;
	};

	TWINKIEX_API std::vector<Plugin*> AllPlugins();
	TWINKIEX_API std::vector<UnloadedPluginInfo> UnloadedPlugins();
	TWINKIEX_API Plugin* GetPluginFromID(const std::string& Id);
	TWINKIEX_API Plugin* GetPluginFromSiteID(int32_t SiteId);
	TWINKIEX_API bool IsDeveloperMode();
	TWINKIEX_API bool IsSchoolModeWhitelisted();

	TWINKIEX_API std::string GetID(Plugin* Target);
	TWINKIEX_API PluginType GetType(Plugin* Target);
	TWINKIEX_API std::string GetName(Plugin* Target);
	TWINKIEX_API std::string GetAuthor(Plugin* Target);
	TWINKIEX_API std::string GetCategory(Plugin* Target);
	TWINKIEX_API std::vector<std::string> GetBlocks(Plugin* Target);
	TWINKIEX_API std::vector<std::string> GetDependencies(Plugin* Target);
	TWINKIEX_API std::vector<std::string> GetOptionalDependencies(Plugin* Target);
	TWINKIEX_API bool HasManifest(Plugin* Target);
	TWINKIEX_API int32_t GetSiteID(Plugin* Target);
	TWINKIEX_API std::string GetVersion(Plugin* Target);
	TWINKIEX_API bool IsEssential(Plugin* Target);
	TWINKIEX_API std::string GetSourcePath(Plugin* Target);
	TWINKIEX_API PluginSource GetSource(Plugin* Target);
	TWINKIEX_API int32_t GetSignatureLevel(Plugin* Target);
	TWINKIEX_API bool IsUnstable(Plugin* Target);
	TWINKIEX_API bool IsEnabled(Plugin* Target);
	TWINKIEX_API void SetEnabled(Plugin* Target, bool Enabled);
	TWINKIEX_API void Enable(Plugin* Target);
	TWINKIEX_API void Disable(Plugin* Target);
	TWINKIEX_API bool IsFavorite(Plugin* Target);
	TWINKIEX_API void SetFavorite(Plugin* Target, bool Favorite);
	TWINKIEX_API std::vector<PluginSetting*> GetSettings(Plugin* Target);
	TWINKIEX_API PluginSetting* GetSetting(Plugin* Target, const std::string& VarName);
	TWINKIEX_API bool HasVisibleSettings(Plugin* Target);

	TWINKIEX_API void OpenSettings(Plugin* Target = nullptr);
	TWINKIEX_API void SaveSettings();
	TWINKIEX_API Plugin* LoadPlugin(const std::string& Path, PluginSource Source, PluginType Type);
	TWINKIEX_API void ReloadPlugin(Plugin* Target);
	TWINKIEX_API void UnloadPlugin(Plugin* Target);

	TWINKIEX_API std::string GetNamespace(PluginSetting* Setting);
	TWINKIEX_API std::string GetVarName(PluginSetting* Setting);
	TWINKIEX_API std::string GetName(PluginSetting* Setting);
	TWINKIEX_API PluginSettingType GetType(PluginSetting* Setting);
	TWINKIEX_API std::string GetTypeName(PluginSetting* Setting);
	TWINKIEX_API std::string GetDescription(PluginSetting* Setting);
	TWINKIEX_API std::string GetCategory(PluginSetting* Setting);
	TWINKIEX_API bool IsVisible(PluginSetting* Setting);
	TWINKIEX_API void Reset(PluginSetting* Setting);
	TWINKIEX_API void Render(PluginSetting* Setting);

	TWINKIEX_API bool ReadBool(PluginSetting* Setting);
	TWINKIEX_API int32_t ReadEnum(PluginSetting* Setting);
	TWINKIEX_API int32_t ReadEnum(PluginSetting* Setting, std::string& Name);
	TWINKIEX_API float ReadFloat(PluginSetting* Setting);
	TWINKIEX_API double ReadDouble(PluginSetting* Setting);
	TWINKIEX_API int8_t ReadInt8(PluginSetting* Setting);
	TWINKIEX_API int16_t ReadInt16(PluginSetting* Setting);
	TWINKIEX_API int32_t ReadInt32(PluginSetting* Setting);
	TWINKIEX_API uint8_t ReadUint8(PluginSetting* Setting);
	TWINKIEX_API uint16_t ReadUint16(PluginSetting* Setting);
	TWINKIEX_API uint32_t ReadUint32(PluginSetting* Setting);
	TWINKIEX_API std::string ReadString(PluginSetting* Setting);
	TWINKIEX_API vec2 ReadVec2(PluginSetting* Setting);
	TWINKIEX_API vec3 ReadVec3(PluginSetting* Setting);
	TWINKIEX_API vec4 ReadVec4(PluginSetting* Setting);

	TWINKIEX_API void WriteBool(PluginSetting* Setting, bool Value);
	TWINKIEX_API void WriteEnum(PluginSetting* Setting, int32_t Value);
	TWINKIEX_API void WriteFloat(PluginSetting* Setting, float Value);
	TWINKIEX_API void WriteDouble(PluginSetting* Setting, double Value);
	TWINKIEX_API void WriteInt8(PluginSetting* Setting, int8_t Value);
	TWINKIEX_API void WriteInt16(PluginSetting* Setting, int16_t Value);
	TWINKIEX_API void WriteInt32(PluginSetting* Setting, int32_t Value);
	TWINKIEX_API void WriteUint8(PluginSetting* Setting, uint8_t Value);
	TWINKIEX_API void WriteUint16(PluginSetting* Setting, uint16_t Value);
	TWINKIEX_API void WriteUint32(PluginSetting* Setting, uint32_t Value);
	TWINKIEX_API void WriteString(PluginSetting* Setting, const std::string& Value);
	TWINKIEX_API void WriteVec2(PluginSetting* Setting, const vec2& Value);
	TWINKIEX_API void WriteVec3(PluginSetting* Setting, const vec3& Value);
	TWINKIEX_API void WriteVec4(PluginSetting* Setting, const vec4& Value);

	TWINKIEX_API std::string OpenplanetVersion();
	TWINKIEX_API std::string OpenplanetVersionDate();
	TWINKIEX_API std::string OpenplanetVersionGitCommit();
	TWINKIEX_API std::string OpenplanetVersionGitBranch();
	TWINKIEX_API std::string OpenplanetBuildInfo();
	TWINKIEX_API std::string OpenplanetInternalID();

	TWINKIEX_API std::string UrlProtocol();
	TWINKIEX_API std::string FromUrlProtocol(const std::string& Path);
	TWINKIEX_API std::string FromModuleUrlProtocol(const std::string& Path = "");

	TWINKIEX_API void ResetOverlayStyle();
	TWINKIEX_API void LoadOverlayStyle(const std::string& Path);
	TWINKIEX_API void ReloadOverlayStyle();

	TWINKIEX_API TextEditorType GetPreferredTextEditor();
	TWINKIEX_API void OpenTextEditor(const std::string& Path, int32_t Line = 0);

	TWINKIEX_API void Terminate();
}
