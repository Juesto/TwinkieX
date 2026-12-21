#pragma once
#include <Utils/Offsets.h>
#include <cstdint>
#include <string>
#include <vector>

namespace TwinkieX::IO
{
	enum class FileMode : int32_t { None = 0, Read = 1, Write = 2, Append = 3 };
	enum class ShareMode : int32_t { None = 0, DenyNone = 1, DenyRead = 2, DenyWrite = 3, DenyReadWrite = 4 };
	enum class NewLineMode : int32_t { CR = 0, LF = 1, CRLF = 2 };

	class FileSource
	{
	public:
		TWINKIEX_API explicit FileSource(const std::string& Filename);
		TWINKIEX_API FileSource(const FileSource& Other);
		TWINKIEX_API FileSource& operator=(const FileSource& Other);
		TWINKIEX_API ~FileSource();

		TWINKIEX_API bool IsValid() const;
		TWINKIEX_API uint64_t Size() const;
		TWINKIEX_API bool Eof() const;
		TWINKIEX_API void SetPos(uint64_t Position);
		TWINKIEX_API uint64_t Pos() const;
		TWINKIEX_API std::vector<uint8_t> Read(uint64_t Count);
		TWINKIEX_API std::string ReadLine();
		TWINKIEX_API std::string ReadToEnd();

	private:
		void* Impl;
		bool Loaded;
	};

	class File
	{
	public:
		TWINKIEX_API File();
		TWINKIEX_API explicit File(const std::string& Filename);
		TWINKIEX_API File(const std::string& Filename, FileMode Mode);
		TWINKIEX_API File(const std::string& Filename, FileMode Mode, ShareMode Share);
		TWINKIEX_API ~File();
		File(const File&) = delete;
		File& operator=(const File&) = delete;

		TWINKIEX_API bool Open(FileMode Mode);
		TWINKIEX_API bool Open(const std::string& Filename, FileMode Mode);
		TWINKIEX_API bool Open(const std::string& Filename, FileMode Mode, ShareMode Share);
		TWINKIEX_API void Close();
		TWINKIEX_API bool IsOpen() const;
		TWINKIEX_API std::string GetFilename() const;
		TWINKIEX_API uint64_t Size();
		TWINKIEX_API bool Eof();
		TWINKIEX_API void Flush();
		TWINKIEX_API FileMode GetMode() const;
		TWINKIEX_API ShareMode GetShareMode() const;
		TWINKIEX_API void SetPos(uint64_t Position);
		TWINKIEX_API uint64_t Pos();
		TWINKIEX_API std::vector<uint8_t> Read(uint64_t Count);
		TWINKIEX_API std::string ReadLine();
		TWINKIEX_API std::string ReadToEnd();

		TWINKIEX_API void Write(const std::vector<uint8_t>& Buffer);
		TWINKIEX_API void Write(uint8_t Value);
		TWINKIEX_API void Write(uint16_t Value);
		TWINKIEX_API void Write(uint32_t Value);
		TWINKIEX_API void Write(uint64_t Value);
		TWINKIEX_API void Write(int8_t Value);
		TWINKIEX_API void Write(int16_t Value);
		TWINKIEX_API void Write(int32_t Value);
		TWINKIEX_API void Write(int64_t Value);
		TWINKIEX_API void Write(float Value);
		TWINKIEX_API void Write(double Value);
		TWINKIEX_API void Write(const std::string& Text);
		TWINKIEX_API void WriteLine(const std::string& Text = "");
		TWINKIEX_API void SetNewLineMode(NewLineMode Mode);

	private:
		void* Impl;
	};

	TWINKIEX_API std::string FromStorageFolder(const std::string& Filename);
	TWINKIEX_API std::string FromDataFolder(const std::string& Filename);
	TWINKIEX_API std::string FromAppFolder(const std::string& Filename);
	TWINKIEX_API std::string FromUserGameFolder(const std::string& Filename);

	TWINKIEX_API bool FileExists(const std::string& Filename);
	TWINKIEX_API uint64_t FileSize(const std::string& Filename);
	TWINKIEX_API int64_t FileCreatedTime(const std::string& Filename);
	TWINKIEX_API int64_t FileModifiedTime(const std::string& Filename);
	TWINKIEX_API void Delete(const std::string& Filename);
	TWINKIEX_API void Copy(const std::string& Source, const std::string& Target);
	TWINKIEX_API void Move(const std::string& Source, const std::string& Target);
	TWINKIEX_API bool FolderExists(const std::string& Folder);
	TWINKIEX_API void CreateFolder(const std::string& Folder, bool Recursive = true);
	TWINKIEX_API void DeleteFolder(const std::string& Folder, bool Recursive = false);
	TWINKIEX_API std::vector<std::string> IndexFolder(const std::string& Folder, bool Recursive);
	TWINKIEX_API void SetClipboard(const std::string& Text);
}

namespace TwinkieX::Path
{
	TWINKIEX_API std::string GetExtension(const std::string& Str);
	TWINKIEX_API bool HasExtension(const std::string& Str);
	TWINKIEX_API std::string ChangeExtension(const std::string& Str, const std::string& Extension);
	TWINKIEX_API std::string RemoveExtension(const std::string& Str);
	TWINKIEX_API std::string Join(const std::string& A, const std::string& B);
	TWINKIEX_API bool Equals(const std::string& A, const std::string& B, bool CaseSensitive = false);
	TWINKIEX_API std::string GetDirectoryName(const std::string& Str);
	TWINKIEX_API std::string GetFileName(const std::string& Str);
	TWINKIEX_API std::string GetFileNameWithoutExtension(const std::string& Str);
	TWINKIEX_API std::string SanitizeFileName(const std::string& Str);
}
