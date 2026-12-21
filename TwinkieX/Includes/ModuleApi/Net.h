#pragma once
#include <Utils/Offsets.h>
#include <ModuleApi/Coroutines.h>
#include <ModuleApi/Json.h>
#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>

namespace TwinkieX::Net
{
	enum class HttpMethod : int32_t { Get, Post, Head, Put, Delete, Patch };

	using HeaderMap = std::unordered_map<std::string, std::string>;

	struct FormPair
	{
		std::string Name;
		std::string Value;

		TWINKIEX_API std::string ToString() const;
	};

	struct HttpRequestAccess;

	class HttpRequest
	{
	public:
		TWINKIEX_API HttpRequest();
		TWINKIEX_API explicit HttpRequest(const std::string& Url);
		TWINKIEX_API HttpRequest(const std::string& Url, const std::string& Body);
		TWINKIEX_API HttpRequest(const HttpRequest& Other);
		TWINKIEX_API HttpRequest(HttpRequest&& Other) noexcept;
		TWINKIEX_API HttpRequest& operator=(const HttpRequest& Other);
		TWINKIEX_API HttpRequest& operator=(HttpRequest&& Other) noexcept;
		TWINKIEX_API ~HttpRequest();

		TWINKIEX_API bool IsValid() const;

		TWINKIEX_API std::string GetUrl() const;
		TWINKIEX_API void SetUrl(const std::string& Url);
		TWINKIEX_API bool GetRedirect() const;
		TWINKIEX_API void SetRedirect(bool Redirect);
		TWINKIEX_API HttpMethod GetMethod() const;
		TWINKIEX_API void SetMethod(HttpMethod Method);
		TWINKIEX_API std::string GetBody() const;
		TWINKIEX_API void SetBody(const std::string& Body);
		TWINKIEX_API HeaderMap GetHeaders() const;
		TWINKIEX_API void SetHeaders(const HeaderMap& Headers);
		TWINKIEX_API void SetHeader(const std::string& Key, const std::string& Content);

		TWINKIEX_API Awaitable Start();
		TWINKIEX_API Awaitable StartToFile(const std::string& Path);
		TWINKIEX_API bool Finished() const;
		TWINKIEX_API int64_t ProgressDownload() const;
		TWINKIEX_API int64_t ProgressDownloadTotal() const;
		TWINKIEX_API int64_t ProgressUpload() const;
		TWINKIEX_API int64_t ProgressUploadTotal() const;
		TWINKIEX_API void Cancel();

		TWINKIEX_API int32_t ResponseCode() const;
		TWINKIEX_API std::string Error() const;
		TWINKIEX_API HeaderMap ResponseHeaders() const;
		TWINKIEX_API std::string ResponseHeader(const std::string& Key) const;
		TWINKIEX_API std::string String() const;
		TWINKIEX_API TwinkieX::Json::Value Json() const;
		TWINKIEX_API void SaveToFile(const std::string& Path) const;
		TWINKIEX_API std::vector<uint8_t> Buffer() const;

	private:
		struct EmptyTag {};
		explicit HttpRequest(EmptyTag);

		friend struct HttpRequestAccess;
		void* Impl;
	};

	class Socket
	{
	public:
		TWINKIEX_API Socket();
		TWINKIEX_API Socket(const Socket& Other);
		TWINKIEX_API Socket(Socket&& Other) noexcept;
		TWINKIEX_API Socket& operator=(const Socket& Other);
		TWINKIEX_API Socket& operator=(Socket&& Other) noexcept;
		TWINKIEX_API ~Socket();

		TWINKIEX_API bool IsValid() const;

		TWINKIEX_API bool Connect(const std::string& Host, uint16_t Port, bool Secure = false);
		TWINKIEX_API bool Listen(const std::string& Host, uint16_t Port);
		TWINKIEX_API bool Listen(uint16_t Port);
		TWINKIEX_API void Close();
		TWINKIEX_API Socket Accept();
		TWINKIEX_API std::string GetRemoteIP() const;
		TWINKIEX_API bool CanRead();
		TWINKIEX_API bool CanWrite();
		TWINKIEX_API bool IsReady();
		TWINKIEX_API bool IsHungUp();
		TWINKIEX_API int32_t Available();

		TWINKIEX_API std::string ReadRaw(int32_t Bytes);
		TWINKIEX_API std::vector<uint8_t> ReadBuffer(int32_t Bytes);
		TWINKIEX_API bool WriteRaw(const std::string& Str);
		TWINKIEX_API bool ReadLine(std::string& Line);
		TWINKIEX_API bool WriteLine(const std::string& Line);

		TWINKIEX_API int8_t ReadInt8();
		TWINKIEX_API int16_t ReadInt16();
		TWINKIEX_API int32_t ReadInt32();
		TWINKIEX_API int64_t ReadInt64();
		TWINKIEX_API uint8_t ReadUint8();
		TWINKIEX_API uint16_t ReadUint16();
		TWINKIEX_API uint32_t ReadUint32();
		TWINKIEX_API uint64_t ReadUint64();
		TWINKIEX_API float ReadFloat();
		TWINKIEX_API double ReadDouble();
		TWINKIEX_API std::string ReadString();

		TWINKIEX_API bool Write(int8_t Number);
		TWINKIEX_API bool Write(int16_t Number);
		TWINKIEX_API bool Write(int32_t Number);
		TWINKIEX_API bool Write(int64_t Number);
		TWINKIEX_API bool Write(uint8_t Number);
		TWINKIEX_API bool Write(uint16_t Number);
		TWINKIEX_API bool Write(uint32_t Number);
		TWINKIEX_API bool Write(uint64_t Number);
		TWINKIEX_API bool Write(float Number);
		TWINKIEX_API bool Write(double Number);
		TWINKIEX_API bool Write(const std::string& Str);
		TWINKIEX_API bool Write(const std::vector<uint8_t>& Buffer, uint64_t Size = 0);

	private:
		struct EmptyTag {};
		explicit Socket(EmptyTag);

		void* Impl;
	};

	TWINKIEX_API std::vector<FormPair> ParseUrlEncodedForm(const std::string& Input);
	TWINKIEX_API std::string WriteUrlEncodedForm(const std::vector<FormPair>& Pairs);

	TWINKIEX_API HttpRequest HttpGet(const std::string& Url);
	TWINKIEX_API HttpRequest HttpPost(const std::string& Url, const std::string& Data = "", const std::string& ContentType = "application/x-www-form-urlencoded");
	TWINKIEX_API HttpRequest HttpHead(const std::string& Url);
	TWINKIEX_API HttpRequest HttpPut(const std::string& Url, const std::string& Data = "", const std::string& ContentType = "application/x-www-form-urlencoded");
	TWINKIEX_API HttpRequest HttpDelete(const std::string& Url);
	TWINKIEX_API HttpRequest HttpPatch(const std::string& Url, const std::string& Data = "", const std::string& ContentType = "application/x-www-form-urlencoded");

	TWINKIEX_API std::string UrlEncode(const std::string& Str);
	TWINKIEX_API std::string UrlDecode(const std::string& Str);
}
