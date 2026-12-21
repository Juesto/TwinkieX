#include "pch.h"
#include <Gecko/LiveCount.h>
#include "Socket.h"
#include <Gecko/Exports/Global/MemoryBuffer/MemoryBuffer.h>
#include <ModuleApi/Net.h>

#pragma warning(push)
#pragma warning(disable : 4365 4574 5039)
#include <winsock2.h>
#include <ws2tcpip.h>
#define SECURITY_WIN32
#include <security.h>
#include <schannel.h>
#pragma warning(pop)

#pragma comment(lib, "ws2_32.lib")
#pragma comment(lib, "secur32.lib")

namespace Gecko::Exports::NetSocket
{
	static void Throw(const std::string& Message)
	{
		if (asIScriptContext* Ctx = asGetActiveContext()) Ctx->SetException(Message.c_str());
	}

	static bool EnsureWinsock()
	{
		static bool Started = []
		{
			WSADATA Data{};
			return WSAStartup(MAKEWORD(2, 2), &Data) == 0;
		}();
		return Started;
	}

	class Socket : public LiveCount<Socket>
	{
		int RefCount = 1;

		SOCKET Handle = INVALID_SOCKET;
		std::string Buffer;
		std::string RemoteIP;

		bool Secure = false;
		std::wstring Host;
		CredHandle Cred{};
		CtxtHandle Context{};
		bool HaveCred = false;
		bool HaveContext = false;
		bool HandshakeDone = false;
		SecPkgContext_StreamSizes Sizes{};
		std::string Encrypted;
		std::string Decrypted;

	public:
		Socket() = default;
		Socket(const Socket&) = delete;
		Socket& operator=(const Socket&) = delete;
		~Socket() { Close(); }

		void AddRef() { RefCount++; }
		void Release() { if (!--RefCount) delete this; }

		void Close()
		{
			if (HaveContext) DeleteSecurityContext(&Context);
			if (HaveCred) FreeCredentialsHandle(&Cred);
			HaveContext = false;
			HaveCred = false;
			HandshakeDone = false;
			Secure = false;
			Encrypted.clear();
			Decrypted.clear();
			if (Handle != INVALID_SOCKET) closesocket(Handle);
			Handle = INVALID_SOCKET;
			Buffer.clear();
		}

		static void SetNonBlocking(SOCKET Target)
		{
			u_long Mode = 1;
			ioctlsocket(Target, FIONBIO, &Mode);
		}

		static std::string AddressToString(const sockaddr* Address)
		{
			char Text[INET6_ADDRSTRLEN] = {};
			if (Address->sa_family == AF_INET) inet_ntop(AF_INET, &((const sockaddr_in*)Address)->sin_addr, Text, sizeof(Text));
			else if (Address->sa_family == AF_INET6) inet_ntop(AF_INET6, &((const sockaddr_in6*)Address)->sin6_addr, Text, sizeof(Text));
			return Text;
		}

		bool SendAll(const char* Data, size_t Size)
		{
			if (Handle == INVALID_SOCKET) return false;
			size_t Sent = 0;
			int Waits = 0;
			while (Sent < Size)
			{
				int Chunk = (int)(std::min)(Size - Sent, (size_t)INT_MAX);
				int Result = send(Handle, Data + Sent, Chunk, 0);
				if (Result >= 0)
				{
					Sent += (size_t)Result;
					continue;
				}
				if (WSAGetLastError() != WSAEWOULDBLOCK or ++Waits > 100) return false;

				fd_set Writable;
				FD_ZERO(&Writable);
				FD_SET(Handle, &Writable);
				timeval Timeout{ 0, 50000 };
				select(0, nullptr, &Writable, nullptr, &Timeout);
			}
			return true;
		}

		bool Connect(const std::string& TargetHost, uint16_t Port, bool UseTls)
		{
			Close();
			if (!EnsureWinsock()) return false;

			addrinfo Hints{};
			Hints.ai_family = AF_UNSPEC;
			Hints.ai_socktype = SOCK_STREAM;
			Hints.ai_protocol = IPPROTO_TCP;
			addrinfo* Results = nullptr;
			int Error = getaddrinfo(TargetHost.c_str(), std::to_string(Port).c_str(), &Hints, &Results);
			if (Error != 0 or !Results)
			{
				Throw(std::format("Unable to get address for host: error {}", Error));
				return false;
			}

			Handle = socket(Results->ai_family, Results->ai_socktype, Results->ai_protocol);
			if (Handle == INVALID_SOCKET)
			{
				freeaddrinfo(Results);
				Throw(std::format("Unable to open TCP socket: error {}", WSAGetLastError()));
				return false;
			}
			SetNonBlocking(Handle);

			RemoteIP = AddressToString(Results->ai_addr);
			int Result = connect(Handle, Results->ai_addr, (int)Results->ai_addrlen);
			freeaddrinfo(Results);
			if (Result != 0 and WSAGetLastError() != WSAEWOULDBLOCK)
			{
				int Code = WSAGetLastError();
				Close();
				Throw(std::format("Unable to connect TCP socket: error {}", Code));
				return false;
			}

			if (UseTls)
			{
				Secure = true;
				Host = std::wstring(TargetHost.begin(), TargetHost.end());
			}
			return true;
		}

		bool Listen(const std::string& ListenHost, uint16_t Port)
		{
			Close();
			if (!EnsureWinsock()) return false;

			addrinfo Hints{};
			Hints.ai_family = AF_UNSPEC;
			Hints.ai_socktype = SOCK_STREAM;
			Hints.ai_protocol = IPPROTO_TCP;
			Hints.ai_flags = AI_PASSIVE;
			addrinfo* Results = nullptr;
			int Error = getaddrinfo(ListenHost.c_str(), std::to_string(Port).c_str(), &Hints, &Results);
			if (Error != 0 or !Results)
			{
				Throw(std::format("Unable to get address for listen host: error {}", Error));
				return false;
			}

			Handle = socket(Results->ai_family, Results->ai_socktype, Results->ai_protocol);
			bool Ok = Handle != INVALID_SOCKET
				and bind(Handle, Results->ai_addr, (int)Results->ai_addrlen) == 0
				and listen(Handle, SOMAXCONN) == 0;
			freeaddrinfo(Results);
			if (!Ok)
			{
				int Code = WSAGetLastError();
				Close();
				Throw(std::format("Unable to open TCP socket for listening: error {}", Code));
				return false;
			}
			SetNonBlocking(Handle);
			return true;
		}

		Socket* Accept()
		{
			if (Handle == INVALID_SOCKET) return nullptr;

			sockaddr_storage Address{};
			int Length = sizeof(Address);
			SOCKET Client = accept(Handle, (sockaddr*)&Address, &Length);
			if (Client == INVALID_SOCKET)
			{
				int Code = WSAGetLastError();
				if (Code != WSAEWOULDBLOCK) Throw(std::format("Unable to accept socket: error {}", Code));
				return nullptr;
			}

			SetNonBlocking(Client);
			auto Accepted = new Socket();
			Accepted->Handle = Client;
			Accepted->RemoteIP = AddressToString((const sockaddr*)&Address);
			return Accepted;
		}

		std::string GetRemoteIP() const { return RemoteIP; }

		bool Writable() const
		{
			if (Handle == INVALID_SOCKET) return false;
			WSAPOLLFD Poll{ Handle, POLLWRNORM, 0 };
			return WSAPoll(&Poll, 1, 0) > 0 and (Poll.revents & POLLWRNORM);
		}

		bool SendToken(SecBuffer& Token)
		{
			bool Ok = true;
			if (Token.pvBuffer and Token.cbBuffer) Ok = SendAll((const char*)Token.pvBuffer, Token.cbBuffer);
			if (Token.pvBuffer) FreeContextBuffer(Token.pvBuffer);
			Token.pvBuffer = nullptr;
			return Ok;
		}

		static constexpr DWORD ContextFlags = ISC_REQ_SEQUENCE_DETECT | ISC_REQ_REPLAY_DETECT | ISC_REQ_CONFIDENTIALITY | ISC_REQ_EXTENDED_ERROR | ISC_REQ_ALLOCATE_MEMORY | ISC_REQ_STREAM;

		bool ReceiveEncrypted()
		{
			char Chunk[16384];
			while (true)
			{
				int Result = recv(Handle, Chunk, sizeof(Chunk), 0);
				if (Result > 0)
				{
					Encrypted.append(Chunk, (size_t)Result);
					continue;
				}
				if (Result == 0) return true;
				int Code = WSAGetLastError();
				if (Code == WSAEWOULDBLOCK) return true;
				Throw(std::format("Unable to read from socket: error {}", Code));
				return false;
			}
		}

		SECURITY_STATUS HandshakeStep()
		{
			if (!HaveCred)
			{
				SCHANNEL_CRED Settings{};
				Settings.dwVersion = SCHANNEL_CRED_VERSION;
				Settings.dwFlags = SCH_CRED_AUTO_CRED_VALIDATION | SCH_CRED_NO_DEFAULT_CREDS | SCH_USE_STRONG_CRYPTO;
				SECURITY_STATUS Status = AcquireCredentialsHandleW(nullptr, (LPWSTR)UNISP_NAME_W, SECPKG_CRED_OUTBOUND, nullptr, &Settings, nullptr, nullptr, &Cred, nullptr);
				if (Status != SEC_E_OK) return Status;
				HaveCred = true;
			}

			SecBuffer OutToken{ 0, SECBUFFER_TOKEN, nullptr };
			SecBufferDesc OutDesc{ SECBUFFER_VERSION, 1, &OutToken };
			DWORD Attributes = 0;

			if (!HaveContext)
			{
				SECURITY_STATUS Status = InitializeSecurityContextW(&Cred, nullptr, Host.data(), ContextFlags, 0, 0, nullptr, 0, &Context, &OutDesc, &Attributes, nullptr);
				if (Status != SEC_I_CONTINUE_NEEDED and Status != SEC_E_OK) return Status;
				HaveContext = true;
				if (!SendToken(OutToken)) return SEC_E_INTERNAL_ERROR;
				return SEC_I_CONTINUE_NEEDED;
			}

			if (!ReceiveEncrypted()) return SEC_E_INTERNAL_ERROR;
			if (Encrypted.empty()) return SEC_I_CONTINUE_NEEDED;

			SecBuffer InBuffers[2] = { { (unsigned long)Encrypted.size(), SECBUFFER_TOKEN, Encrypted.data() }, { 0, SECBUFFER_EMPTY, nullptr } };
			SecBufferDesc InDesc{ SECBUFFER_VERSION, 2, InBuffers };
			SECURITY_STATUS Status = InitializeSecurityContextW(&Cred, &Context, Host.data(), ContextFlags, 0, 0, &InDesc, 0, nullptr, &OutDesc, &Attributes, nullptr);
			if (Status == SEC_E_INCOMPLETE_MESSAGE) return SEC_I_CONTINUE_NEEDED;
			if (Status != SEC_E_OK and Status != SEC_I_CONTINUE_NEEDED)
			{
				if (OutToken.pvBuffer) FreeContextBuffer(OutToken.pvBuffer);
				return Status;
			}

			if (!SendToken(OutToken)) return SEC_E_INTERNAL_ERROR;
			if (InBuffers[1].BufferType == SECBUFFER_EXTRA) Encrypted.erase(0, Encrypted.size() - InBuffers[1].cbBuffer);
			else Encrypted.clear();

			if (Status == SEC_E_OK)
			{
				QueryContextAttributesW(&Context, SECPKG_ATTR_STREAM_SIZES, &Sizes);
				HandshakeDone = true;
			}
			return Status;
		}

		bool IsReady()
		{
			if (Handle == INVALID_SOCKET) return true;
			if (!Writable()) return false;
			if (!Secure or HandshakeDone) return true;

			SECURITY_STATUS Status = HandshakeStep();
			if (Status == SEC_E_OK) return true;
			if (Status == SEC_I_CONTINUE_NEEDED) return false;

			Close();
			Throw(std::format("SSL handshake failed (error -0x{:04X})", (uint32_t)Status));
			return false;
		}

		bool IsHungUp()
		{
			if (Handle == INVALID_SOCKET) return true;
			WSAPOLLFD Poll{ Handle, POLLRDNORM, 0 };
			int Result = WSAPoll(&Poll, 1, 0);
			if (Result < 0)
			{
				Throw(std::format("Unable to check socket hangup: error {}", WSAGetLastError()));
				return false;
			}
			return (Poll.revents & (POLLHUP | POLLERR)) != 0;
		}

		bool Decrypt()
		{
			if (!ReceiveEncrypted()) return false;
			while (!Encrypted.empty())
			{
				SecBuffer Buffers[4] = { { (unsigned long)Encrypted.size(), SECBUFFER_DATA, Encrypted.data() }, { 0, SECBUFFER_EMPTY, nullptr }, { 0, SECBUFFER_EMPTY, nullptr }, { 0, SECBUFFER_EMPTY, nullptr } };
				SecBufferDesc Desc{ SECBUFFER_VERSION, 4, Buffers };
				SECURITY_STATUS Status = DecryptMessage(&Context, &Desc, 0, nullptr);
				if (Status == SEC_E_INCOMPLETE_MESSAGE) break;
				if (Status != SEC_E_OK and Status != SEC_I_RENEGOTIATE and Status != SEC_I_CONTEXT_EXPIRED) return false;

				std::string Extra;
				for (const SecBuffer& Item : Buffers)
				{
					if (Item.BufferType == SECBUFFER_DATA) Decrypted.append((const char*)Item.pvBuffer, Item.cbBuffer);
					if (Item.BufferType == SECBUFFER_EXTRA) Extra.assign((const char*)Item.pvBuffer, Item.cbBuffer);
				}
				Encrypted = std::move(Extra);

				if (Status == SEC_I_CONTEXT_EXPIRED) break;
				if (Status == SEC_I_RENEGOTIATE)
				{
					SecBuffer InBuffers[2] = { { (unsigned long)Encrypted.size(), SECBUFFER_TOKEN, Encrypted.empty() ? nullptr : Encrypted.data() }, { 0, SECBUFFER_EMPTY, nullptr } };
					SecBufferDesc InDesc{ SECBUFFER_VERSION, 2, InBuffers };
					SecBuffer OutToken{ 0, SECBUFFER_TOKEN, nullptr };
					SecBufferDesc OutDesc{ SECBUFFER_VERSION, 1, &OutToken };
					DWORD Attributes = 0;
					SECURITY_STATUS Renegotiate = InitializeSecurityContextW(&Cred, &Context, Host.data(), ContextFlags, 0, 0, &InDesc, 0, nullptr, &OutDesc, &Attributes, nullptr);
					SendToken(OutToken);
					if (Renegotiate != SEC_E_OK and Renegotiate != SEC_I_CONTINUE_NEEDED) return false;
					if (InBuffers[1].BufferType == SECBUFFER_EXTRA) Encrypted.erase(0, Encrypted.size() - InBuffers[1].cbBuffer);
					else Encrypted.clear();
				}
			}
			return true;
		}

		void Fill(size_t Count)
		{
			if (Handle == INVALID_SOCKET or Count == 0) return;

			if (Secure)
			{
				if (!HandshakeDone) return;
				Decrypt();
				size_t Take = (std::min)(Count, Decrypted.size());
				Buffer.append(Decrypted, 0, Take);
				Decrypted.erase(0, Take);
				return;
			}

			std::string Chunk(Count, '\0');
			int Result = recv(Handle, Chunk.data(), (int)(std::min)(Count, (size_t)INT_MAX), 0);
			if (Result > 0)
			{
				Buffer.append(Chunk.data(), (size_t)Result);
				return;
			}
			if (Result < 0 and WSAGetLastError() != WSAEWOULDBLOCK) Throw(std::format("Unable to read from socket: error {}", WSAGetLastError()));
		}

		int Available()
		{
			Fill(64);
			return (int)(std::min)(Buffer.size(), (size_t)INT_MAX);
		}

		bool CanRead()
		{
			return Available() > 0;
		}

		template<typename T>
		T ReadValue()
		{
			T Value{};
			Fill(sizeof(T));
			if (Buffer.size() < sizeof(T))
			{
				Throw(std::format("Not enough bytes available, {} required, {} available", sizeof(T), Buffer.size()));
				return Value;
			}
			memcpy(&Value, Buffer.data(), sizeof(T));
			Buffer.erase(0, sizeof(T));
			return Value;
		}

		std::string ReadRaw(int Bytes)
		{
			if (Bytes <= 0) return {};
			size_t Wanted = (size_t)Bytes;
			if (Buffer.size() < Wanted) Fill(Wanted - Buffer.size());
			size_t Take = (std::min)(Wanted, Buffer.size());
			std::string Result = Buffer.substr(0, Take);
			Buffer.erase(0, Take);
			Result.resize(Wanted, '\0');
			return Result;
		}

		bool ReadLine(std::string& Line)
		{
			Fill(256);
			size_t End = Buffer.find('\n');
			if (End == std::string::npos) return false;
			Line = Buffer.substr(0, End + 1);
			Buffer.erase(0, End + 1);
			return true;
		}

		std::string ReadString()
		{
			uint32_t Length = ReadValue<uint32_t>();
			if (asIScriptContext* Ctx = asGetActiveContext(); Ctx and Ctx->GetState() == asEXECUTION_EXCEPTION) return {};
			return ReadRaw((int)(std::min)(Length, (uint32_t)INT_MAX));
		}

		bool WriteRaw(const void* Data, size_t Size)
		{
			if (Handle == INVALID_SOCKET) return false;
			if (!Secure) return SendAll((const char*)Data, Size);
			if (!HandshakeDone) return false;

			size_t Offset = 0;
			while (Offset < Size)
			{
				size_t Chunk = (std::min)(Size - Offset, (size_t)Sizes.cbMaximumMessage);
				std::string Message(Sizes.cbHeader + Chunk + Sizes.cbTrailer, '\0');
				memcpy(Message.data() + Sizes.cbHeader, (const char*)Data + Offset, Chunk);

				SecBuffer Buffers[4] = {
					{ Sizes.cbHeader, SECBUFFER_STREAM_HEADER, Message.data() },
					{ (unsigned long)Chunk, SECBUFFER_DATA, Message.data() + Sizes.cbHeader },
					{ Sizes.cbTrailer, SECBUFFER_STREAM_TRAILER, Message.data() + Sizes.cbHeader + Chunk },
					{ 0, SECBUFFER_EMPTY, nullptr },
				};
				SecBufferDesc Desc{ SECBUFFER_VERSION, 4, Buffers };
				if (EncryptMessage(&Context, 0, &Desc, 0) != SEC_E_OK) return false;
				if (!SendAll(Message.data(), Buffers[0].cbBuffer + Buffers[1].cbBuffer + Buffers[2].cbBuffer)) return false;
				Offset += Chunk;
			}
			return true;
		}
	};

	/*
	!CompatMeta
	for     Net
	with    Net::Socket@ Socket()
	with    void $beh5()
	with    void $beh6()
	being   behavior
	of      Socket
	declare full
	since   v1.0.0
	!CompatMeta
	*/
	static Socket* Socket_Factory() { return new Socket(); }

	/*
	!CompatMeta
	for     Net
	with    bool Connect(const string&in host, uint16 port, bool secure = false)
	with    bool Listen(const string&in host, uint16 port)
	with    bool Listen(uint16 port)
	with    void Close()
	with    Net::Socket@ Accept()
	with    string GetRemoteIP()
	with    bool CanRead()
	with    bool CanWrite()
	with    bool IsReady()
	with    bool IsHungUp()
	with    int Available()
	with    string ReadRaw(int bytes)
	with    MemoryBuffer@ ReadBuffer(int bytes)
	with    bool WriteRaw(const string&in str)
	with    bool ReadLine(string&out str)
	with    bool WriteLine(const string&in)
	with    int8 ReadInt8()
	with    int16 ReadInt16()
	with    int ReadInt32()
	with    int64 ReadInt64()
	with    uint8 ReadUint8()
	with    uint16 ReadUint16()
	with    uint ReadUint32()
	with    uint64 ReadUint64()
	with    float ReadFloat()
	with    double ReadDouble()
	with    string ReadString()
	with    bool Write(int8)
	with    bool Write(int16)
	with    bool Write(int)
	with    bool Write(int64)
	with    bool Write(uint8)
	with    bool Write(uint16)
	with    bool Write(uint)
	with    bool Write(uint64)
	with    bool Write(float)
	with    bool Write(double)
	with    bool Write(const string&in)
	with    bool Write(MemoryBuffer&in, uint64 size = 0)
	being   method
	of      Socket
	declare full
	since   v1.0.0
	!CompatMeta
	*/
	static bool Socket_Connect(const std::string& Host, uint16_t Port, bool UseTls, Socket* Self) { return Self->Connect(Host, Port, UseTls); }
	static bool Socket_ListenHost(const std::string& Host, uint16_t Port, Socket* Self) { return Self->Listen(Host, Port); }
	static bool Socket_Listen(uint16_t Port, Socket* Self) { return Self->Listen("0.0.0.0", Port); }
	static void Socket_Close(Socket* Self) { Self->Close(); }
	static Socket* Socket_Accept(Socket* Self) { return Self->Accept(); }
	static std::string Socket_GetRemoteIP(Socket* Self) { return Self->GetRemoteIP(); }

	static bool Socket_CanRead(Socket* Self)
	{
		static bool Warned = false;
		if (!Warned) LoggertAngelscript.warn(u8"DEPRECATED: socket.CanRead() is deprecated, please use socket.Available() or socket.IsReady() instead!");
		Warned = true;
		return Self->CanRead();
	}

	static bool Socket_CanWrite(Socket* Self)
	{
		static bool Warned = false;
		if (!Warned) LoggertAngelscript.warn(u8"DEPRECATED: socket.CanWrite() is deprecated, please use socket.IsReady() instead!");
		Warned = true;
		return Self->IsReady();
	}

	static bool Socket_IsReady(Socket* Self) { return Self->IsReady(); }
	static bool Socket_IsHungUp(Socket* Self) { return Self->IsHungUp(); }
	static int Socket_Available(Socket* Self) { return Self->Available(); }
	static std::string Socket_ReadRaw(int Bytes, Socket* Self) { return Self->ReadRaw(Bytes); }

	static MemoryBuffer* Socket_ReadBuffer(int Bytes, Socket* Self)
	{
		std::string Data = Self->ReadRaw(Bytes);
		return new MemoryBuffer(Data.data(), Data.size());
	}

	static bool Socket_WriteRaw(const std::string& Text, Socket* Self) { return Self->WriteRaw(Text.data(), Text.size()); }
	static bool Socket_ReadLine(std::string& Line, Socket* Self) { return Self->ReadLine(Line); }
	static bool Socket_WriteLine(const std::string& Text, Socket* Self) { std::string Line = Text + "\n"; return Self->WriteRaw(Line.data(), Line.size()); }
	static std::string Socket_ReadString(Socket* Self) { return Self->ReadString(); }

	template<typename T>
	static T Socket_Read(Socket* Self) { return Self->ReadValue<T>(); }

	template<typename T>
	static bool Socket_Write(T Value, Socket* Self) { return Self->WriteRaw(&Value, sizeof(T)); }

	static bool Socket_WriteString(const std::string& Text, Socket* Self)
	{
		uint32_t Length = (uint32_t)Text.size();
		std::string Data((const char*)&Length, sizeof(Length));
		Data += Text;
		return Self->WriteRaw(Data.data(), Data.size());
	}

	static bool Socket_WriteBuffer(MemoryBuffer& Buffer, uint64_t Size, Socket* Self)
	{
		uint64_t Position = Buffer.GetPosition();
		uint64_t Remaining = Buffer.GetSize() > Position ? Buffer.GetSize() - Position : 0;
		if (Size == 0) Size = Remaining;
		if (Size > Remaining)
		{
			Throw("Not enough data left in the buffer to read");
			return false;
		}
		return Self->WriteRaw(Buffer.GetData() + Position, (size_t)Size);
	}

	int64_t LiveSocketCount()
	{
		return Socket::Live();
	}

	void Registrar(asIScriptEngine* Engine)
	{
		Engine->SetDefaultNamespace("Net");
		Engine->RegisterObjectType("Socket", 0, asOBJ_REF);
		Engine->RegisterObjectBehaviour("Socket", asBEHAVE_FACTORY, "Net::Socket@ f()", asFUNCTION(Socket_Factory), asCALL_CDECL);
		Engine->RegisterObjectBehaviour("Socket", asBEHAVE_ADDREF, "void f()", asMETHOD(Socket, AddRef), asCALL_THISCALL);
		Engine->RegisterObjectBehaviour("Socket", asBEHAVE_RELEASE, "void f()", asMETHOD(Socket, Release), asCALL_THISCALL);

		auto Method = [Engine](const char* Decl, const asSFuncPtr& Fn) { Engine->RegisterObjectMethod("Socket", Decl, Fn, asCALL_CDECL_OBJLAST); };
		Method("bool Connect(const string&in host, uint16 port, bool secure = false)", asFUNCTION(Socket_Connect));
		Method("bool Listen(const string&in host, uint16 port)", asFUNCTION(Socket_ListenHost));
		Method("bool Listen(uint16 port)", asFUNCTION(Socket_Listen));
		Method("void Close()", asFUNCTION(Socket_Close));
		Method("Net::Socket@ Accept()", asFUNCTION(Socket_Accept));
		Method("string GetRemoteIP()", asFUNCTION(Socket_GetRemoteIP));
		Method("bool CanRead()", asFUNCTION(Socket_CanRead));
		Method("bool CanWrite()", asFUNCTION(Socket_CanWrite));
		Method("bool IsReady()", asFUNCTION(Socket_IsReady));
		Method("bool IsHungUp()", asFUNCTION(Socket_IsHungUp));
		Method("int Available()", asFUNCTION(Socket_Available));
		Method("string ReadRaw(int bytes)", asFUNCTION(Socket_ReadRaw));
		Method("MemoryBuffer@+ ReadBuffer(int bytes)", asFUNCTION(Socket_ReadBuffer));
		Method("bool WriteRaw(const string&in str)", asFUNCTION(Socket_WriteRaw));
		Method("bool ReadLine(string&out str)", asFUNCTION(Socket_ReadLine));
		Method("bool WriteLine(const string&in)", asFUNCTION(Socket_WriteLine));
		Method("int8 ReadInt8()", asFUNCTION(Socket_Read<int8_t>));
		Method("int16 ReadInt16()", asFUNCTION(Socket_Read<int16_t>));
		Method("int ReadInt32()", asFUNCTION(Socket_Read<int32_t>));
		Method("int64 ReadInt64()", asFUNCTION(Socket_Read<int64_t>));
		Method("uint8 ReadUint8()", asFUNCTION(Socket_Read<uint8_t>));
		Method("uint16 ReadUint16()", asFUNCTION(Socket_Read<uint16_t>));
		Method("uint ReadUint32()", asFUNCTION(Socket_Read<uint32_t>));
		Method("uint64 ReadUint64()", asFUNCTION(Socket_Read<uint64_t>));
		Method("float ReadFloat()", asFUNCTION(Socket_Read<float>));
		Method("double ReadDouble()", asFUNCTION(Socket_Read<double>));
		Method("string ReadString()", asFUNCTION(Socket_ReadString));
		Method("bool Write(int8)", asFUNCTION(Socket_Write<int8_t>));
		Method("bool Write(int16)", asFUNCTION(Socket_Write<int16_t>));
		Method("bool Write(int)", asFUNCTION(Socket_Write<int32_t>));
		Method("bool Write(int64)", asFUNCTION(Socket_Write<int64_t>));
		Method("bool Write(uint8)", asFUNCTION(Socket_Write<uint8_t>));
		Method("bool Write(uint16)", asFUNCTION(Socket_Write<uint16_t>));
		Method("bool Write(uint)", asFUNCTION(Socket_Write<uint32_t>));
		Method("bool Write(uint64)", asFUNCTION(Socket_Write<uint64_t>));
		Method("bool Write(float)", asFUNCTION(Socket_Write<float>));
		Method("bool Write(double)", asFUNCTION(Socket_Write<double>));
		Method("bool Write(const string&in)", asFUNCTION(Socket_WriteString));
		Method("bool Write(MemoryBuffer&in, uint64 size = 0)", asFUNCTION(Socket_WriteBuffer));

		Engine->SetDefaultNamespace("");
	}
}

namespace TwinkieX::Net
{
	namespace GS = Gecko::Exports::NetSocket;

	static GS::Socket* SocketOf(void* Impl)
	{
		return (GS::Socket*)Impl;
	}

	template<typename T>
	static T ReadFrom(void* Impl)
	{
		return Impl ? GS::Socket_Read<T>(SocketOf(Impl)) : T{};
	}

	template<typename T>
	static bool WriteTo(void* Impl, T Number)
	{
		return Impl and GS::Socket_Write<T>(Number, SocketOf(Impl));
	}

	Socket::Socket() : Impl(GS::Socket_Factory()) {}
	Socket::Socket(EmptyTag) : Impl(nullptr) {}

	Socket::Socket(const Socket& Other) : Impl(Other.Impl)
	{
		if (Impl) SocketOf(Impl)->AddRef();
	}

	Socket::Socket(Socket&& Other) noexcept : Impl(Other.Impl)
	{
		Other.Impl = nullptr;
	}

	Socket& Socket::operator=(const Socket& Other)
	{
		if (Other.Impl) SocketOf(Other.Impl)->AddRef();
		if (Impl) SocketOf(Impl)->Release();
		Impl = Other.Impl;
		return *this;
	}

	Socket& Socket::operator=(Socket&& Other) noexcept
	{
		if (this == &Other) return *this;
		if (Impl) SocketOf(Impl)->Release();
		Impl = Other.Impl;
		Other.Impl = nullptr;
		return *this;
	}

	Socket::~Socket()
	{
		if (Impl) SocketOf(Impl)->Release();
	}

	bool Socket::IsValid() const { return Impl != nullptr; }

	bool Socket::Connect(const std::string& Host, uint16_t Port, bool Secure) { return Impl and GS::Socket_Connect(Host, Port, Secure, SocketOf(Impl)); }
	bool Socket::Listen(const std::string& Host, uint16_t Port) { return Impl and GS::Socket_ListenHost(Host, Port, SocketOf(Impl)); }
	bool Socket::Listen(uint16_t Port) { return Impl and GS::Socket_Listen(Port, SocketOf(Impl)); }
	void Socket::Close() { if (Impl) GS::Socket_Close(SocketOf(Impl)); }

	Socket Socket::Accept()
	{
		Socket Accepted(EmptyTag{});
		if (Impl) Accepted.Impl = GS::Socket_Accept(SocketOf(Impl));
		return Accepted;
	}

	std::string Socket::GetRemoteIP() const { return Impl ? GS::Socket_GetRemoteIP(SocketOf(Impl)) : std::string(); }
	bool Socket::CanRead() { return Impl and GS::Socket_CanRead(SocketOf(Impl)); }
	bool Socket::CanWrite() { return Impl and GS::Socket_CanWrite(SocketOf(Impl)); }
	bool Socket::IsReady() { return Impl and GS::Socket_IsReady(SocketOf(Impl)); }
	bool Socket::IsHungUp() { return not Impl or GS::Socket_IsHungUp(SocketOf(Impl)); }
	int32_t Socket::Available() { return Impl ? GS::Socket_Available(SocketOf(Impl)) : 0; }

	std::string Socket::ReadRaw(int32_t Bytes) { return Impl ? GS::Socket_ReadRaw(Bytes, SocketOf(Impl)) : std::string(); }

	std::vector<uint8_t> Socket::ReadBuffer(int32_t Bytes)
	{
		std::string Data = ReadRaw(Bytes);
		return std::vector<uint8_t>((const uint8_t*)Data.data(), (const uint8_t*)Data.data() + Data.size());
	}

	bool Socket::WriteRaw(const std::string& Str) { return Impl and GS::Socket_WriteRaw(Str, SocketOf(Impl)); }
	bool Socket::ReadLine(std::string& Line) { return Impl and GS::Socket_ReadLine(Line, SocketOf(Impl)); }
	bool Socket::WriteLine(const std::string& Line) { return Impl and GS::Socket_WriteLine(Line, SocketOf(Impl)); }

	int8_t Socket::ReadInt8() { return ReadFrom<int8_t>(Impl); }
	int16_t Socket::ReadInt16() { return ReadFrom<int16_t>(Impl); }
	int32_t Socket::ReadInt32() { return ReadFrom<int32_t>(Impl); }
	int64_t Socket::ReadInt64() { return ReadFrom<int64_t>(Impl); }
	uint8_t Socket::ReadUint8() { return ReadFrom<uint8_t>(Impl); }
	uint16_t Socket::ReadUint16() { return ReadFrom<uint16_t>(Impl); }
	uint32_t Socket::ReadUint32() { return ReadFrom<uint32_t>(Impl); }
	uint64_t Socket::ReadUint64() { return ReadFrom<uint64_t>(Impl); }
	float Socket::ReadFloat() { return ReadFrom<float>(Impl); }
	double Socket::ReadDouble() { return ReadFrom<double>(Impl); }
	std::string Socket::ReadString() { return Impl ? GS::Socket_ReadString(SocketOf(Impl)) : std::string(); }

	bool Socket::Write(int8_t Number) { return WriteTo<int8_t>(Impl, Number); }
	bool Socket::Write(int16_t Number) { return WriteTo<int16_t>(Impl, Number); }
	bool Socket::Write(int32_t Number) { return WriteTo<int32_t>(Impl, Number); }
	bool Socket::Write(int64_t Number) { return WriteTo<int64_t>(Impl, Number); }
	bool Socket::Write(uint8_t Number) { return WriteTo<uint8_t>(Impl, Number); }
	bool Socket::Write(uint16_t Number) { return WriteTo<uint16_t>(Impl, Number); }
	bool Socket::Write(uint32_t Number) { return WriteTo<uint32_t>(Impl, Number); }
	bool Socket::Write(uint64_t Number) { return WriteTo<uint64_t>(Impl, Number); }
	bool Socket::Write(float Number) { return WriteTo<float>(Impl, Number); }
	bool Socket::Write(double Number) { return WriteTo<double>(Impl, Number); }
	bool Socket::Write(const std::string& Str) { return Impl and GS::Socket_WriteString(Str, SocketOf(Impl)); }

	bool Socket::Write(const std::vector<uint8_t>& Buffer, uint64_t Size)
	{
		if (not Impl) return false;
		uint64_t Count = Size == 0 ? (uint64_t)Buffer.size() : Size;
		if (Count > (uint64_t)Buffer.size()) return false;
		return SocketOf(Impl)->WriteRaw(Buffer.data(), (size_t)Count);
	}
}
