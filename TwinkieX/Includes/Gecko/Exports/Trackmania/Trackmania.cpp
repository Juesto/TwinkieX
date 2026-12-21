#include "pch.h"
#include "Trackmania.h"
#include <Gecko/Exports/GeckoAutoExport.h>
#include <Twinkie/Twinkie.h>
#include <Gecko/Exports/Math/Math.h>
#include <ModuleApi/Trackmania.h>
#include <algorithm>
#include <memory>
#include <unordered_map>
#include <unordered_set>

#undef GetObject
#undef RegisterClass

namespace Gecko::Exports::Trackmania
{
	std::unordered_map<uint32_t, CMwClassInfo*> ClassIDToInfo;
	std::unordered_map<std::string, CMwClassInfo*> ClassNameToInfo;
#ifdef X64
	std::unordered_map<uint32_t, CMwEnumInfo*> EnumIDToInfo;
	std::unordered_map<std::string, CMwEnumInfo*> EnumNameToInfo;
#endif

	static std::vector<GeckoExport> s_BaseExports;
	static std::vector<GeckoExport> s_Exports;

#define FASTARRAY_METHOD(Decl_, Ptr_, Conv_)          GECKO_EXPORT_METHOD(s_BaseExports, "", "MwFastArray<T>", Decl_, Ptr_, Conv_)
#define FASTARRAY_BEHAVIOUR(Beh_, Decl_, Ptr_, Conv_) GECKO_EXPORT_BEHAVIOUR(s_BaseExports, "", "MwFastArray<T>", Beh_, Decl_, Ptr_, Conv_)
#define FASTBUFFER_METHOD(Decl_, Ptr_, Conv_)          GECKO_EXPORT_METHOD(s_BaseExports, "", "MwFastBuffer<T>", Decl_, Ptr_, Conv_)
#define FASTBUFFER_BEHAVIOUR(Beh_, Decl_, Ptr_, Conv_) GECKO_EXPORT_BEHAVIOUR(s_BaseExports, "", "MwFastBuffer<T>", Beh_, Decl_, Ptr_, Conv_)

	static bool AllowStringSubtypes = false;

	using TwinkieX::Trackmania::EBufferElement;
	using TwinkieX::Trackmania::ListView;

	namespace BaseTypes
	{
		//static void __cdecl CMwNod_AddRef(CMwNod* Nod)
		//{
		//	Nod->ReferenceCount++;
		//}

		//static void __cdecl CMwNod_RemoveRef(CMwNod* Nod)
		//{
		//	Nod->ReferenceCount--;
		//}

		/*
		!CompatMeta
		for     Global
		with    uint get_Length() const
		as      uint get_Length()
		being   method
		of      MwFastArray
		declare full
		since   v0.1.0
		!CompatMeta
		*/
		static uint32_t __cdecl CFastArray_Length(CFastArrayGen* Array)
		{
			return Array->Size;
		}
		FASTARRAY_METHOD("const uint get_Length() property", asFUNCTION(CFastArray_Length), asCALL_CDECL_OBJLAST);

		// Size in bytes of one element of a MwFastArray<T> instance
		static uint32_t CFastArray_ElemSize(asIScriptEngine* Engine, asITypeInfo* ArrayType)
		{
			int SubTypeId = ArrayType->GetSubTypeId();

			if (SubTypeId == asTYPEID_BOOL)
				return sizeof(uint32_t);

			if ((SubTypeId & asTYPEID_MASK_OBJECT) == 0)
				return Engine->GetSizeOfPrimitiveType(SubTypeId);

			if (SubTypeId & asTYPEID_OBJHANDLE)
				return sizeof(void*);

			auto SubType = Engine->GetTypeInfoById(SubTypeId);
			if (SubType->GetFlags() & asOBJ_VALUE)
				return SubType->GetSize();

			return sizeof(void*);
		}

		static void __cdecl CFastArray_opIndex(asIScriptGeneric* Script)
		{
			auto Engine = Script->GetEngine();
			uint32_t ElemSize = CFastArray_ElemSize(Engine, Engine->GetTypeInfoById(Script->GetObjectTypeId()));

			uint32_t Idx = Script->GetArgDWord(0);
			CFastArrayGen* Array = (CFastArrayGen*)Script->GetObject();

			if (Idx >= Array->Size || !Array->Ptr)
			{
				if (auto Ctx = asGetActiveContext()) Ctx->SetException("Index out of range in buffer");
				return;
			}

			Script->SetReturnAddress(Array->Get(Idx, ElemSize));
		}
		/*
		!CompatMeta
		for     Global
		with    T& opIndex(uint index)
		with    const T& opIndex(uint index) const
		being   method
		of      MwFastArray
		declare full
		since   v1.0.0
		!CompatMeta
		*/
		FASTARRAY_METHOD("T& opIndex(uint index)", asFUNCTION(CFastArray_opIndex), asCALL_GENERIC);
		FASTARRAY_METHOD("const T& opIndex(uint index) const", asFUNCTION(CFastArray_opIndex), asCALL_GENERIC);

		/*
		!CompatMeta
		for     Global
		with    uint get_Length() const
		as      uint get_Length()
		being   method
		of      MwFastBuffer
		declare full
		since   v1.0.0
		!CompatMeta
		*/
		static uint32_t __cdecl CFastBuffer_Length(CFastBufferGen* Buffer)
		{
			return Buffer->Size;
		}
		FASTBUFFER_METHOD("const uint get_Length() property", asFUNCTION(CFastBuffer_Length), asCALL_CDECL_OBJLAST);

		static void __cdecl CFastBuffer_opIndex(asIScriptGeneric* Script)
		{
			auto Engine = Script->GetEngine();
			uint32_t ElemSize = CFastArray_ElemSize(Engine, Engine->GetTypeInfoById(Script->GetObjectTypeId()));

			uint32_t Idx = Script->GetArgDWord(0);
			CFastBufferGen* Buffer = (CFastBufferGen*)Script->GetObject();

			if (Idx >= Buffer->Size || !Buffer->Ptr)
			{
				if (auto Ctx = asGetActiveContext()) Ctx->SetException("Index out of range in buffer");
				return;
			}

			Script->SetReturnAddress(Buffer->Get(Idx, ElemSize));
		}
		/*
		!CompatMeta
		for     Global
		with    T& opIndex(uint index)
		with    const T& opIndex(uint index) const
		being   method
		of      MwFastBuffer
		declare full
		since   v1.0.0
		!CompatMeta
		*/
		FASTBUFFER_METHOD("T& opIndex(uint index)", asFUNCTION(CFastBuffer_opIndex), asCALL_GENERIC);
		FASTBUFFER_METHOD("const T& opIndex(uint index) const", asFUNCTION(CFastBuffer_opIndex), asCALL_GENERIC);

		static bool __cdecl CFastArray_TemplateCallback(asITypeInfo* ArrayType, bool& DontGarbageCollect)
		{
			DontGarbageCollect = true;

			int SubTypeId = ArrayType->GetSubTypeId();
			if (SubTypeId == asTYPEID_VOID) return false;

			if ((SubTypeId & asTYPEID_MASK_OBJECT) && !(SubTypeId & asTYPEID_OBJHANDLE))
			{
				auto SubType = ArrayType->GetEngine()->GetTypeInfoById(SubTypeId);
				if ((SubType->GetFlags() & asOBJ_VALUE) && !(SubType->GetFlags() & asOBJ_POD))
				{
					std::string_view Name = SubType->GetName();
					if (AllowStringSubtypes && (Name == "string" || Name == "wstring")) return true;

					// TODO: Raise an error here
					return false;
				}
			}

			return true;
		}
		FASTARRAY_BEHAVIOUR(asBEHAVE_TEMPLATE_CALLBACK, "bool f(int&in, bool&out)", asFUNCTION(CFastArray_TemplateCallback), asCALL_CDECL);
		FASTBUFFER_BEHAVIOUR(asBEHAVE_TEMPLATE_CALLBACK, "bool f(int&in, bool&out)", asFUNCTION(CFastArray_TemplateCallback), asCALL_CDECL);

		// All arrays made by a script
		static std::unordered_set<CFastArrayGen*> OwnedArrays;

		static void CFastArray_FreeBuffer(asIScriptEngine* Engine, asITypeInfo* ArrayType, CFastArrayGen* Array)
		{
			if (not Array->Ptr) return;

			int SubTypeId = ArrayType->GetSubTypeId();
			if (SubTypeId & asTYPEID_OBJHANDLE)
			{
				auto SubType = Engine->GetTypeInfoById(SubTypeId);
				auto Elems = (void**)Array->Ptr;
				for (uint32_t i = 0; i < Array->Size; i++)
					if (Elems[i]) Engine->ReleaseScriptObject(Elems[i], SubType);
			}

			delete[] (uint8_t*)Array->Ptr;
			Array->Ptr = nullptr;
			Array->Size = 0;
		}

		static void CFastArray_Construct(asITypeInfo* ArrayType, uint32_t Size, void* Memory)
		{
			CFastArrayGen* NewArray = new (Memory) CFastArrayGen();
			OwnedArrays.insert(NewArray);

#ifdef X86
			// Also copy the vftable because yes, arrays have vftables now
			// Evil hack incoming
			static uintptr_t CachedVf = 0;
			if (!CachedVf)
			{
				auto& Twinkie = gTwinkie.TrackmaniaMgr;
				auto Resources = Twinkie.ParamGet<CMwNod*>(Twinkie.GetApp(), "Resources");
				auto AudioSources = Resources ? Twinkie.ParamGet<CFastArrayGen>(Resources, "AudioSources") : nullptr;
				if (AudioSources) CachedVf = AudioSources->vf;
			}

			// TODO: Something better ^^
			NewArray->vf = CachedVf;
#endif
			if (Size == 0) return;

			uint32_t ElemSize = CFastArray_ElemSize(ArrayType->GetEngine(), ArrayType);

			NewArray->Ptr = new uint8_t[(size_t)Size * ElemSize]();
			NewArray->Size = Size;
		}


		static void CFastArray_ctor(asIScriptGeneric* Script)
		{
			asITypeInfo* ArrayType = *(asITypeInfo**)Script->GetAddressOfArg(0);
			CFastArray_Construct(ArrayType, 0, Script->GetObject());
		}
		FASTARRAY_BEHAVIOUR(asBEHAVE_CONSTRUCT, "void f(int&in)", asFUNCTION(CFastArray_ctor), asCALL_GENERIC);

		/*
		!CompatMeta
		for     Global
		with    MwFastArray(int&in)
		as      MwFastArray(int&in)
		being   behavior
		of      MwFastArray
		declare full
		since   v0.1.0
		!CompatMeta
		*/
		static void CFastArray_ctorSize(asIScriptGeneric* Script)
		{
			asITypeInfo* ArrayType = *(asITypeInfo**)Script->GetAddressOfArg(0);
			CFastArray_Construct(ArrayType, Script->GetArgDWord(1), Script->GetObject());
		}
		FASTARRAY_BEHAVIOUR(asBEHAVE_CONSTRUCT, "void f(int&in, uint)", asFUNCTION(CFastArray_ctorSize), asCALL_GENERIC);

		/*
		!CompatMeta
		for     Global
		with    ~MwFastArray()
		as      ~MwFastArray()
		being   behavior
		of      MwFastArray
		declare full
		since   v0.1.0
		!CompatMeta
		*/
		static void CFastArray_dtor(asIScriptGeneric* Script)
		{
			auto Engine = Script->GetEngine();
			auto Array = (CFastArrayGen*)Script->GetObject();

			if (!OwnedArrays.erase(Array)) return;

			CFastArray_FreeBuffer(Engine, Engine->GetTypeInfoById(Script->GetObjectTypeId()), Array);
		}
		FASTARRAY_BEHAVIOUR(asBEHAVE_DESTRUCT, "void f()", asFUNCTION(CFastArray_dtor), asCALL_GENERIC);

		/*
		!CompatMeta
		for     Global
		with    MwFastArray<T>& opAssign(const MwFastArray<T>&in)
		as      MwFastArray<T>& opAssign(const MwFastArray<T>&in)
		being   method
		of      MwFastArray
		declare full
		since   v0.1.0
		!CompatMeta
		*/
		static void CFastArray_opAssign(asIScriptGeneric* Script)
		{
			auto Engine = Script->GetEngine();
			auto Dst = (CFastArrayGen*)Script->GetObject();
			auto Src = (CFastArrayGen*)Script->GetArgObject(0);

			Script->SetReturnAddress(Dst);

			if (Dst == Src) return;

			if (!OwnedArrays.contains(Dst))
			{
				if (auto Ctx = asGetActiveContext()) (void)0; // TODO: Raise an error, cannot assign to nod's array
				return;
			}

			auto ArrayType = Engine->GetTypeInfoById(Script->GetObjectTypeId());
			int SubTypeId = ArrayType->GetSubTypeId();
			uint32_t ElemSize = CFastArray_ElemSize(Engine, ArrayType);

			uint8_t* NewPtr = nullptr;
			uint32_t NewSize = (Src->Ptr ? Src->Size : 0);
			if (NewSize)
			{
				NewPtr = new uint8_t[(size_t)NewSize * ElemSize];
				memcpy(NewPtr, Src->Ptr, (size_t)NewSize * ElemSize);

				if (SubTypeId & asTYPEID_OBJHANDLE)
				{
					auto SubType = Engine->GetTypeInfoById(SubTypeId);
					auto Elems = (void**)NewPtr;
					for (uint32_t i = 0; i < NewSize; i++)
						if (Elems[i]) Engine->AddRefScriptObject(Elems[i], SubType);
				}
			}

			CFastArray_FreeBuffer(Engine, ArrayType, Dst);

			Dst->Ptr = NewPtr;
			Dst->Size = NewSize;
		}
		FASTARRAY_METHOD("MwFastArray<T>& opAssign(const MwFastArray<T>&in)", asFUNCTION(CFastArray_opAssign), asCALL_GENERIC);

		static void ContainerError(const char* Message)
		{
			if (auto Ctx = asGetActiveContext()) Ctx->SetException(Message);
		}

		static uint32_t GenericElemSize(asIScriptGeneric* Script)
		{
			auto Engine = Script->GetEngine();
			return CFastArray_ElemSize(Engine, Engine->GetTypeInfoById(Script->GetObjectTypeId()));
		}

		static int GenericSubTypeId(asIScriptGeneric* Script)
		{
			return Script->GetEngine()->GetTypeInfoById(Script->GetObjectTypeId())->GetSubTypeId();
		}

		static bool IsPlainSubType(asIScriptEngine* Engine, int SubTypeId)
		{
			if (!(SubTypeId & asTYPEID_MASK_OBJECT) or (SubTypeId & asTYPEID_OBJHANDLE)) return true;
			return (Engine->GetTypeInfoById(SubTypeId)->GetFlags() & asOBJ_POD) != 0;
		}

		static void ReleaseHandles(asIScriptEngine* Engine, int SubTypeId, void* Ptr, uint32_t First, uint32_t Count)
		{
			if (!(SubTypeId & asTYPEID_OBJHANDLE) or !Ptr) return;
			auto SubType = Engine->GetTypeInfoById(SubTypeId);
			auto Elems = (void**)Ptr;
			for (uint32_t Idx = First; Idx < First + Count; Idx++)
				if (Elems[Idx]) Engine->ReleaseScriptObject(Elems[Idx], SubType);
		}

		static void AddRefHandles(asIScriptEngine* Engine, int SubTypeId, void* Ptr, uint32_t Count)
		{
			if (!(SubTypeId & asTYPEID_OBJHANDLE) or !Ptr) return;
			auto SubType = Engine->GetTypeInfoById(SubTypeId);
			auto Elems = (void**)Ptr;
			for (uint32_t Idx = 0; Idx < Count; Idx++)
				if (Elems[Idx]) Engine->AddRefScriptObject(Elems[Idx], SubType);
		}

		static std::unordered_set<CFastBufferGen*> OwnedBuffers;

		/*
		!CompatMeta
		for     Global
		with    MwFastBuffer(int&in)
		with    ~MwFastBuffer()
		being   behavior
		of      MwFastBuffer
		declare full
		since   v1.0.0
		!CompatMeta
		*/
		static void CFastBuffer_ctor(asIScriptGeneric* Script)
		{
			OwnedBuffers.insert(new (Script->GetObject()) CFastBufferGen());
		}
		FASTBUFFER_BEHAVIOUR(asBEHAVE_CONSTRUCT, "void f(int&in)", asFUNCTION(CFastBuffer_ctor), asCALL_GENERIC);

		static void CFastBuffer_dtor(asIScriptGeneric* Script)
		{
			auto Buffer = (CFastBufferGen*)Script->GetObject();
			if (!OwnedBuffers.erase(Buffer)) return;

			ReleaseHandles(Script->GetEngine(), GenericSubTypeId(Script), Buffer->Ptr, 0, Buffer->Size);
			delete[] (uint8_t*)Buffer->Ptr;
			Buffer->Ptr = nullptr;
			Buffer->Size = 0;
			Buffer->Capacity = 0;
		}
		FASTBUFFER_BEHAVIOUR(asBEHAVE_DESTRUCT, "void f()", asFUNCTION(CFastBuffer_dtor), asCALL_GENERIC);

		namespace GameAllocator
		{
			using NewFn = void*(__cdecl*)(size_t);
			using DeleteFn = void(__cdecl*)(void*);

			static uintptr_t CallTarget(const char* Sig, uintptr_t Offset)
			{
				uintptr_t Found = gTwinkie.TrackmaniaMgr.SigScan(Sig);
				if (!Found or *(const uint8_t*)(Found + Offset) != 0xE8) return 0;

				int32_t Relative = 0;
				memcpy(&Relative, (const void*)(Found + Offset + 1), sizeof(Relative));
				return Found + Offset + 5 + (intptr_t)Relative;
			}

			static NewFn New()
			{
				static const auto Fn = (NewFn)CallTarget(O_SIG_OPERATOR_NEW, O_SIGOFF_OPERATOR_NEW);
				return Fn;
			}

			static DeleteFn Delete()
			{
				static const auto Fn = (DeleteFn)CallTarget(O_SIG_OPERATOR_DELETE, O_SIGOFF_OPERATOR_DELETE);
				return Fn;
			}

#ifdef X86
			static HANDLE PrivateHeap()
			{
				auto PushHeap = (const uint8_t*)New() + O_SIGOFF_OPERATOR_NEW_PUSHHEAP_X86;
				if (!New() or PushHeap[0] != 0xFF or PushHeap[1] != 0x35) return nullptr;

				HANDLE* Heap = nullptr;
				memcpy(&Heap, PushHeap + 2, sizeof(Heap));
				return *Heap;
			}
#endif

			using MsizeFn = size_t(__cdecl*)(void*);

			static size_t TryGetBlockSize(MsizeFn Msize, HANDLE Heap, void* Block)
			{
				__try
				{
					return Msize ? Msize(Block) : HeapSize(Heap, 0, Block);
				}
				__except (EXCEPTION_EXECUTE_HANDLER)
				{
					return SIZE_MAX;
				}
			}

			static bool IsPrivateMemory(const void* Block)
			{
				MEMORY_BASIC_INFORMATION Info{};
				return VirtualQuery(Block, &Info, sizeof(Info)) and Info.State == MEM_COMMIT and Info.Type == MEM_PRIVATE;
			}

			static bool GetBlockSize(void* Block, size_t& Size)
			{
				static const auto Msize = (MsizeFn)gTwinkie.TrackmaniaMgr.SigScan(O_SIG_MSIZE);
				HANDLE Heap = nullptr;
#ifdef X86
				if (!Msize) Heap = PrivateHeap();
#endif
				if (!Msize and !Heap) return false;

				Size = TryGetBlockSize(Msize, Heap, Block);
				return Size != SIZE_MAX;
			}

			static size_t ExpectedBlockSize(size_t Requested)
			{
				Requested = (std::max)(Requested, (size_t)1);
#ifdef X86
				if (IsGame(EGame::Trackmania1)) return (Requested + 15) & ~(size_t)15;
#endif
				return Requested;
			}
		}

		static bool CFastBuffer_HeaderSize(const CFastBufferGen* Buffer, EBufferElement Element, uint32_t& HeaderSize)
		{
			HeaderSize = 0;
			if (!Buffer->Ptr)
			{
#ifdef X86
				if (Element == EBufferElement::Unknown) return false;
				if (Element == EBufferElement::Destructible) HeaderSize = sizeof(void*);
#else
				(void)Element;
#endif
				return true;
			}

			uintptr_t Misalignment = (uintptr_t)Buffer->Ptr % (2 * sizeof(void*));
			if (!Misalignment) return true;
			if (Misalignment != sizeof(void*)) return false;

			HeaderSize = sizeof(void*);
			return *(const uint32_t*)((const uint8_t*)Buffer->Ptr - HeaderSize) == Buffer->Capacity;
		}

		static bool CFastBuffer_IsMistyped(const CFastBufferGen* Buffer, uint32_t ElemSize)
		{
			uint32_t HeaderSize = 0;
			size_t BlockSize = 0;
			if (!Buffer->Ptr or !Buffer->Capacity or OwnedBuffers.contains((CFastBufferGen*)Buffer)) return false;
			if (!CFastBuffer_HeaderSize(Buffer, EBufferElement::Unknown, HeaderSize)) return false;
			if (!GameAllocator::GetBlockSize((uint8_t*)Buffer->Ptr - HeaderSize, BlockSize)) return false;
			if (BlockSize == GameAllocator::ExpectedBlockSize((size_t)Buffer->Capacity * ElemSize + HeaderSize) or BlockSize < HeaderSize) return false;

			size_t RealElemSize = (BlockSize - HeaderSize) / Buffer->Capacity;
			if (RealElemSize <= ElemSize or BlockSize != GameAllocator::ExpectedBlockSize(RealElemSize * Buffer->Capacity + HeaderSize)) return false;
			return GameAllocator::IsPrivateMemory(Buffer->Ptr);
		}

		static bool CFastBuffer_GrowGameOwned(CFastBufferGen* Buffer, uint32_t Count, uint32_t ElemSize, EBufferElement Element)
		{
			auto New = GameAllocator::New();
			auto Delete = GameAllocator::Delete();
			uint32_t HeaderSize = 0;
			if (!New or !Delete or Buffer->Size > Buffer->Capacity) return false;
			if (!CFastBuffer_HeaderSize(Buffer, Element, HeaderSize)) return false;

			bool CanHaveSpares = Element != EBufferElement::Unknown or ElemSize == sizeof(uint32_t) or ElemSize == sizeof(void*);
			uint64_t NewCapacity = Count;
			if (CanHaveSpares) NewCapacity = (std::max)(NewCapacity, (uint64_t)Buffer->Capacity + Buffer->Capacity / 2);
			uint64_t NewSize = NewCapacity * ElemSize + HeaderSize;
			if (NewSize > INT32_MAX) return false;

			size_t OldSize = Buffer->Ptr ? (size_t)Buffer->Capacity * ElemSize : 0;
			auto OldBlock = Buffer->Ptr ? (uint8_t*)Buffer->Ptr - HeaderSize : nullptr;
			size_t BlockSize = 0;
			if (OldBlock and (!GameAllocator::IsPrivateMemory(OldBlock) or !GameAllocator::GetBlockSize(OldBlock, BlockSize) or BlockSize != GameAllocator::ExpectedBlockSize(OldSize + HeaderSize))) return false;

			auto Block = (uint8_t*)New((size_t)NewSize);
			if (!Block) return false;

			memset(Block, 0, (size_t)NewSize);
			if (HeaderSize) *(uint32_t*)Block = (uint32_t)NewCapacity;
			if (OldSize) memcpy(Block + HeaderSize, Buffer->Ptr, OldSize);

			Buffer->Ptr = Block + HeaderSize;
			Buffer->Capacity = (uint32_t)NewCapacity;
			if (OldBlock) Delete(OldBlock);
			return true;
		}

		static bool CFastBuffer_Reserve(CFastBufferGen* Buffer, uint32_t Count, uint32_t ElemSize, EBufferElement Element, const void*& Value)
		{
			if (Count and CFastBuffer_IsMistyped(Buffer, ElemSize)) return false;
			if (Count <= Buffer->Capacity and (Buffer->Ptr or Count == 0)) return true;

			auto OldPtr = (uintptr_t)Buffer->Ptr;
			uintptr_t ValueOffset = (uintptr_t)Value - OldPtr;
			bool IsValueInside = OldPtr and (uintptr_t)Value >= OldPtr and ValueOffset < (size_t)Buffer->Capacity * ElemSize;

			if (OwnedBuffers.contains(Buffer))
			{
				uint32_t NewCapacity = (std::max)(Count, Buffer->Capacity * 2);
				auto NewPtr = new uint8_t[(size_t)NewCapacity * ElemSize]();
				if (Buffer->Ptr) memcpy(NewPtr, Buffer->Ptr, (size_t)Buffer->Size * ElemSize);
				delete[] (uint8_t*)Buffer->Ptr;
				Buffer->Ptr = NewPtr;
				Buffer->Capacity = NewCapacity;
			}
			else if (!CFastBuffer_GrowGameOwned(Buffer, Count, ElemSize, Element))
			{
				return false;
			}

			if (IsValueInside) Value = (const uint8_t*)Buffer->Ptr + ValueOffset;
			return true;
		}

		static EBufferElement ElementKind(asIScriptEngine* Engine, int SubTypeId)
		{
			if (SubTypeId & asTYPEID_OBJHANDLE) return EBufferElement::Unknown;
			return SubTypeId == Engine->GetTypeIdByDecl("MwId") ? EBufferElement::Destructible : EBufferElement::Plain;
		}

		static void GrowError(const CFastBufferGen* Buffer)
		{
			ContainerError(Buffer->Ptr ? "Unable to add to a buffer owned by the game" : "Unable to add to a nod buffer that the game hasn't allocated yet");
		}

		/*
		!CompatMeta
		for     Global
		with    MwFastBuffer<T>& opAssign(const MwFastBuffer<T>&in)
		with    void Add(const T&in value)
		with    MwFastBuffer<T>& Remove(uint index)
		with    MwFastBuffer<T>& RemoveRange(uint index, uint count)
		being   method
		of      MwFastBuffer
		declare full
		since   v1.0.0
		!CompatMeta
		*/
		static void CFastBuffer_opAssign(asIScriptGeneric* Script)
		{
			auto Engine = Script->GetEngine();
			auto Dst = (CFastBufferGen*)Script->GetObject();
			auto Src = (CFastBufferGen*)Script->GetArgObject(0);
			Script->SetReturnAddress(Dst);
			if (Dst == Src) return;

			int SubTypeId = GenericSubTypeId(Script);
			if (!IsPlainSubType(Engine, SubTypeId))
			{
				ContainerError("Unsupported element type");
				return;
			}

			uint32_t ElemSize = GenericElemSize(Script);
			uint32_t Count = Src->Ptr ? Src->Size : 0;
			AddRefHandles(Engine, SubTypeId, Src->Ptr, Count);

			if (OwnedBuffers.contains(Dst))
			{
				uint8_t* NewPtr = Count ? new uint8_t[(size_t)Count * ElemSize] : nullptr;
				if (Count) memcpy(NewPtr, Src->Ptr, (size_t)Count * ElemSize);
				ReleaseHandles(Engine, SubTypeId, Dst->Ptr, 0, Dst->Size);
				delete[] (uint8_t*)Dst->Ptr;
				Dst->Ptr = NewPtr;
				Dst->Size = Count;
				Dst->Capacity = Count;
				return;
			}

			const void* Values = Src->Ptr;
			if (!CFastBuffer_Reserve(Dst, Count, ElemSize, ElementKind(Engine, SubTypeId), Values))
			{
				ReleaseHandles(Engine, SubTypeId, Src->Ptr, 0, Count);
				GrowError(Dst);
				return;
			}

			ReleaseHandles(Engine, SubTypeId, Dst->Ptr, 0, Dst->Size);
			if (Count) memmove(Dst->Ptr, Values, (size_t)Count * ElemSize);
			if ((SubTypeId & asTYPEID_OBJHANDLE) and Count < Dst->Size) memset(Dst->Get(Count, ElemSize), 0, (size_t)(Dst->Size - Count) * ElemSize);
			Dst->Size = Count;
		}
		FASTBUFFER_METHOD("MwFastBuffer<T>& opAssign(const MwFastBuffer<T>&in)", asFUNCTION(CFastBuffer_opAssign), asCALL_GENERIC);

		static void CFastBuffer_Add(asIScriptGeneric* Script)
		{
			auto Engine = Script->GetEngine();
			auto Buffer = (CFastBufferGen*)Script->GetObject();
			const void* Value = Script->GetArgAddress(0);

			int SubTypeId = GenericSubTypeId(Script);
			if (!IsPlainSubType(Engine, SubTypeId))
			{
				ContainerError("Unsupported element type");
				return;
			}

			uint32_t ElemSize = GenericElemSize(Script);
			if (!CFastBuffer_Reserve(Buffer, Buffer->Size + 1, ElemSize, ElementKind(Engine, SubTypeId), Value))
			{
				GrowError(Buffer);
				return;
			}

			void* Slot = Buffer->Get(Buffer->Size, ElemSize);
			if (SubTypeId & asTYPEID_OBJHANDLE)
			{
				void* Object = *(void**)Value;
				*(void**)Slot = Object;
				if (Object) Engine->AddRefScriptObject(Object, Engine->GetTypeInfoById(SubTypeId));
			}
			else if (SubTypeId == asTYPEID_BOOL)
			{
				*(uint32_t*)Slot = *(bool*)Value ? 1 : 0;
			}
			else
			{
				memcpy(Slot, Value, ElemSize);
			}
			Buffer->Size++;
		}
		FASTBUFFER_METHOD("void Add(const T&in value)", asFUNCTION(CFastBuffer_Add), asCALL_GENERIC);

		static void ShiftOut(CFastBufferGen* Buffer, uint32_t Index, uint32_t Count, uint32_t ElemSize)
		{
			auto Elems = (uint8_t*)Buffer->Ptr;
			if (Elems and Count) std::rotate(Elems + (size_t)Index * ElemSize, Elems + ((size_t)Index + Count) * ElemSize, Elems + (size_t)Buffer->Size * ElemSize);
			Buffer->Size -= Count;
		}

		static void CFastBuffer_RemoveSpan(asIScriptGeneric* Script, uint32_t Index, uint32_t Count)
		{
			auto Buffer = (CFastBufferGen*)Script->GetObject();
			if ((uint64_t)Index + Count > Buffer->Size or (Count == 1 and Index >= Buffer->Size))
			{
				ContainerError("Index out of range in buffer");
				return;
			}

			uint32_t ElemSize = GenericElemSize(Script);
			if (Count and CFastBuffer_IsMistyped(Buffer, ElemSize))
			{
				ContainerError("Unable to remove from a buffer owned by the game");
				return;
			}

			int SubTypeId = GenericSubTypeId(Script);
			ReleaseHandles(Script->GetEngine(), SubTypeId, Buffer->Ptr, Index, Count);
			if ((SubTypeId & asTYPEID_OBJHANDLE) and Buffer->Ptr and Count) memset(Buffer->Get(Index, ElemSize), 0, (size_t)Count * ElemSize);

			ShiftOut(Buffer, Index, Count, ElemSize);
			Script->SetReturnAddress(Buffer);
		}

		static void CFastBuffer_Remove(asIScriptGeneric* Script)
		{
			CFastBuffer_RemoveSpan(Script, Script->GetArgDWord(0), 1);
		}
		FASTBUFFER_METHOD("MwFastBuffer<T>& Remove(uint index)", asFUNCTION(CFastBuffer_Remove), asCALL_GENERIC);

		static void CFastBuffer_RemoveRange(asIScriptGeneric* Script)
		{
			CFastBuffer_RemoveSpan(Script, Script->GetArgDWord(0), Script->GetArgDWord(1));
		}
		FASTBUFFER_METHOD("MwFastBuffer<T>& RemoveRange(uint index, uint count)", asFUNCTION(CFastBuffer_RemoveRange), asCALL_GENERIC);

		struct MwSArrayGen
		{
			void* Ptr = nullptr;
			uint32_t Size = 0;
		};

		struct MwStridedArrayGen
		{
			void* Ptr = nullptr;
			uint32_t Stride = 0;
			uint32_t Count = 0;
		};

		struct MwFastBufferCatGen
		{
			CFastBufferGen Items;
			CFastBufferGen Cats;
			void* Extra[2] = {};
		};

		struct MwNodPoolGen
		{
			void* Unk00 = nullptr;
			uint32_t Count = 0;
			uint32_t Unk0C = 0;
			void* Unk10 = nullptr;
			void* Unk18 = nullptr;
			void* Unk20 = nullptr;
			void** Nods = nullptr;
			void* Unk30 = nullptr;
		};

		template<typename T>
		static void Container_ctor(asIScriptGeneric* Script)
		{
			new (Script->GetObject()) T();
		}

		static void Container_dtor(asIScriptGeneric*) {}

		static void SArray_opIndex(asIScriptGeneric* Script)
		{
			auto Array = (MwSArrayGen*)Script->GetObject();
			uint32_t Idx = Script->GetArgDWord(0);
			if (Idx >= Array->Size or !Array->Ptr)
			{
				ContainerError("Index out of range in buffer");
				return;
			}
			Script->SetReturnAddress((uint8_t*)Array->Ptr + (size_t)Idx * GenericElemSize(Script));
		}

		static uint32_t SArray_Length(MwSArrayGen* Array)
		{
			return Array->Size;
		}

		static void SArray_opAssign(asIScriptGeneric* Script)
		{
			auto Dst = (MwSArrayGen*)Script->GetObject();
			auto Src = (MwSArrayGen*)Script->GetArgObject(0);
			Dst->Ptr = Src->Ptr;
			Dst->Size = Src->Size;
			Script->SetReturnAddress(Dst);
		}

		static void StridedArray_opIndex(asIScriptGeneric* Script)
		{
			auto Array = (MwStridedArrayGen*)Script->GetObject();
			uint32_t Idx = Script->GetArgDWord(0);
			if (Idx >= Array->Count or !Array->Ptr)
			{
				ContainerError("Index out of range in buffer");
				return;
			}
			Script->SetReturnAddress((uint8_t*)Array->Ptr + (size_t)Idx * Array->Stride);
		}

		static uint32_t StridedArray_Length(MwStridedArrayGen* Array)
		{
			return Array->Count;
		}

#ifdef X86
		static void StridedArray_opAssign(asIScriptGeneric* Script)
		{
			auto Dst = (MwStridedArrayGen*)Script->GetObject();
			*Dst = *(const MwStridedArrayGen*)Script->GetArgObject(0);
			Script->SetReturnAddress(Dst);
		}
#endif

		static void NodPool_opIndex(asIScriptGeneric* Script)
		{
			auto Pool = (MwNodPoolGen*)Script->GetObject();
			uint32_t Idx = Script->GetArgDWord(0);
			if (Idx >= Pool->Count or !Pool->Nods)
			{
				ContainerError("Index out of range in buffer");
				return;
			}
			Script->SetReturnAddress(&Pool->Nods[Idx]);
		}

		static uint32_t NodPool_Length(MwNodPoolGen* Pool)
		{
			return Pool->Count;
		}

		/*
		!CompatMeta
		for     Global
		with    MwSArray(int&in)
		with    ~MwSArray()
		being   behavior
		of      MwSArray
		declare full
		since   v1.0.0
		!CompatMeta
		*/
		/*
		!CompatMeta
		for     Global
		with    MwSArray<T>& opAssign(const MwSArray<T>&in)
		with    T& opIndex(uint index)
		with    const T& opIndex(uint index) const
		with    uint get_Length() const
		being   method
		of      MwSArray
		declare full
		since   v1.0.0
		!CompatMeta
		*/
		/*
		!CompatMeta
		for     Global
		with    MwStridedArray(int&in)
		with    ~MwStridedArray()
		being   behavior
		of      MwStridedArray
		declare full
		since   v1.0.0
		!CompatMeta
		*/
		/*
		!CompatMeta
		for     Global
		with    T& opIndex(uint index)
		with    const T& opIndex(uint index) const
		with    uint get_Length() const
		being   method
		of      MwStridedArray
		declare full
		since   v1.0.0
		!CompatMeta
		*/
		/*
		!CompatMeta
		for     Global
		with    MwFastBufferCat(int&in)
		with    ~MwFastBufferCat()
		being   behavior
		of      MwFastBufferCat
		declare full
		since   v1.0.0
		!CompatMeta
		*/
		/*
		!CompatMeta
		for     Global
		with    MwRefBuffer(int&in)
		with    ~MwRefBuffer()
		being   behavior
		of      MwRefBuffer
		declare full
		since   v1.0.0
		!CompatMeta
		*/
		/*
		!CompatMeta
		for     Global
		with    T& opIndex(uint index)
		with    const T& opIndex(uint index) const
		with    uint get_Length() const
		being   method
		of      MwRefBuffer
		declare full
		since   v1.0.0
		!CompatMeta
		*/
		/*
		!CompatMeta
		for     Global
		with    MwNodPool(int&in)
		with    ~MwNodPool()
		being   behavior
		of      MwNodPool
		declare full
		since   v1.0.0
		!CompatMeta
		*/
		/*
		!CompatMeta
		for     Global
		with    T& opIndex(uint index)
		with    const T& opIndex(uint index) const
		with    uint get_Length() const
		being   method
		of      MwNodPool
		declare full
		since   v1.0.0
		!CompatMeta
		*/
		/*
		!CompatMeta
		for     Global
		with    MwVirtualArray(int&in)
		with    ~MwVirtualArray()
		being   behavior
		of      MwVirtualArray
		declare full
		since   v1.0.0
		!CompatMeta
		*/
		/*
		!CompatMeta
		for     Global
		with    T& opIndex(uint index)
		with    const T& opIndex(uint index) const
		with    uint get_Length() const
		being   method
		of      MwVirtualArray
		declare full
		since   v1.0.0
		!CompatMeta
		*/
		/*
		!CompatMeta
		for     Global
		with    MwArrayInPlaceDyn(int&in)
		with    ~MwArrayInPlaceDyn()
		being   behavior
		of      MwArrayInPlaceDyn
		declare full
		since   v1.0.0
		!CompatMeta
		*/
		/*
		!CompatMeta
		for     Global
		with    T& opIndex(uint index)
		with    const T& opIndex(uint index) const
		with    uint get_Length() const
		being   method
		of      MwArrayInPlaceDyn
		declare full
		since   v1.0.0
		!CompatMeta
		*/
		template<typename T>
		static void RegisterContainer(asIScriptEngine* Engine, const char* Name, asDWORD Traits)
		{
			Engine->RegisterObjectType(Name, sizeof(T), asOBJ_VALUE | asOBJ_TEMPLATE | Traits);
			Engine->RegisterObjectBehaviour(Name, asBEHAVE_TEMPLATE_CALLBACK, "bool f(int&in, bool&out)", asFUNCTION(CFastArray_TemplateCallback), asCALL_CDECL);
			Engine->RegisterObjectBehaviour(Name, asBEHAVE_CONSTRUCT, "void f(int&in)", asFUNCTION(Container_ctor<T>), asCALL_GENERIC);
			Engine->RegisterObjectBehaviour(Name, asBEHAVE_DESTRUCT, "void f()", asFUNCTION(Container_dtor), asCALL_GENERIC);
		}

		static void RegisterIndexing(asIScriptEngine* Engine, const char* Name, asGENFUNC_t Index, const asSFuncPtr& Length)
		{
			Engine->RegisterObjectMethod(Name, "T& opIndex(uint index)", asFUNCTION(Index), asCALL_GENERIC);
			Engine->RegisterObjectMethod(Name, "const T& opIndex(uint index) const", asFUNCTION(Index), asCALL_GENERIC);
			Engine->RegisterObjectMethod(Name, "uint get_Length() const property", Length, asCALL_CDECL_OBJLAST);
		}

		static void RegisterContainers(asIScriptEngine* Engine)
		{
			RegisterContainer<MwSArrayGen>(Engine, "MwSArray<T>", asOBJ_APP_CLASS_CDA);
			Engine->RegisterObjectMethod("MwSArray<T>", "MwSArray<T>& opAssign(const MwSArray<T>&in)", asFUNCTION(SArray_opAssign), asCALL_GENERIC);
			RegisterIndexing(Engine, "MwSArray<T>", SArray_opIndex, asFUNCTION(SArray_Length));

			RegisterContainer<MwStridedArrayGen>(Engine, "MwStridedArray<T>", asOBJ_APP_CLASS_CD);
			RegisterIndexing(Engine, "MwStridedArray<T>", StridedArray_opIndex, asFUNCTION(StridedArray_Length));
#ifdef X86
			Engine->RegisterObjectMethod("MwStridedArray<T>", "MwStridedArray<T>& opAssign(const MwStridedArray<T>&in)", asFUNCTION(StridedArray_opAssign), asCALL_GENERIC);
#endif

			RegisterContainer<MwFastBufferCatGen>(Engine, "MwFastBufferCat<T>", asOBJ_APP_CLASS_CD);

			RegisterContainer<MwSArrayGen>(Engine, "MwRefBuffer<T>", asOBJ_APP_CLASS_CD);
			RegisterIndexing(Engine, "MwRefBuffer<T>", SArray_opIndex, asFUNCTION(SArray_Length));

			RegisterContainer<MwNodPoolGen>(Engine, "MwNodPool<T>", asOBJ_APP_CLASS_CD);
			RegisterIndexing(Engine, "MwNodPool<T>", NodPool_opIndex, asFUNCTION(NodPool_Length));

			RegisterContainer<MwSArrayGen>(Engine, "MwVirtualArray<T>", asOBJ_APP_CLASS_CD);
			RegisterIndexing(Engine, "MwVirtualArray<T>", SArray_opIndex, asFUNCTION(SArray_Length));

			RegisterContainer<MwSArrayGen>(Engine, "MwArrayInPlaceDyn<T>", asOBJ_APP_CLASS_CD);
			RegisterIndexing(Engine, "MwArrayInPlaceDyn<T>", SArray_opIndex, asFUNCTION(SArray_Length));
		}

		// Registers all base types used by the game.
		static void RegistrarBaseTypes(asIScriptEngine* Engine)
		{
			Engine->RegisterObjectType("MwFastArray<T>", sizeof(CFastArrayGen), asOBJ_VALUE | asOBJ_TEMPLATE | asGetTypeTraits<CFastArrayGen>());
			Engine->RegisterObjectType("MwFastBuffer<T>", sizeof(CFastBufferGen), asOBJ_VALUE | asOBJ_TEMPLATE | asOBJ_APP_CLASS_CDA);
			RegisterAll(Engine, s_BaseExports);
			RegisterContainers(Engine);
		}
	}

	// CGameApp@ GetApp()
	static CMwNod* __stdcall GetApp()
	{
		return gTwinkie.TrackmaniaMgr.GetApp();
	}
	/*
	!CompatMeta
	for     Global
	with    CGameCtnApp@ GetApp()
	as      CGameCtnApp@ GetApp()
	being   function
	declare full
	games   TMCN
	since   v0.1.0
	!CompatMeta
	*/
	/*
	!CompatMeta
	for     Global
	with    CGameCtnApp@ GetApp()
	as      CGameApp@ GetApp()
	being   function
	declare full
	games   TMU, ESWC, TMSX, TMO, TMS, TM1
	since   v0.1.0
	!CompatMeta
	*/
#ifdef X64
	GECKO_EXPORT_FN_EX(s_Exports, "", "CGameCtnApp@ GetApp()", asFUNCTION(GetApp), asCALL_STDCALL);
#else
	GECKO_EXPORT_FN_EX(s_Exports, "", "CGameApp@ GetApp()", asFUNCTION(GetApp), asCALL_STDCALL);
#endif

	/*
	!CompatMeta
	for     Global
	with    CMwCmdBufferCore@ GetCmdBufferCore()
	with    CSystemConfig@ GetSystemConfig()
	with    CSystemFidFile@ GetFidFromNod(const ?&in)
	being   function
	declare full
	since   v1.0.0
	!CompatMeta
	*/
	static CMwNod* __stdcall GetCmdBufferCore()
	{
		return gTwinkie.TrackmaniaMgr.GetCmdBufferCore();
	}
	GECKO_EXPORT_FN_EX(s_Exports, "", "CMwCmdBufferCore@ GetCmdBufferCore()", asFUNCTION(GetCmdBufferCore), asCALL_STDCALL);

	static CMwNod* __stdcall GetSystemConfig()
	{
		return gTwinkie.TrackmaniaMgr.GetSystemConfig();
	}
	GECKO_EXPORT_FN_EX(s_Exports, "", "CSystemConfig@ GetSystemConfig()", asFUNCTION(GetSystemConfig), asCALL_STDCALL);

	CMwNod* NodFromVarArg(asIScriptEngine* Engine, void* Ref, int TypeId)
	{
		asITypeInfo* Type = (TypeId & asTYPEID_MASK_OBJECT) ? Engine->GetTypeInfoById(TypeId) : nullptr;
		if (!Type or not ClassNameToInfo.contains(Type->GetName()))
		{
			if (auto Ctx = asGetActiveContext()) Ctx->SetException("Expected a nod");
			return nullptr;
		}
		if (!Ref) return nullptr;
		return (TypeId & asTYPEID_OBJHANDLE) ? *(CMwNod**)Ref : (CMwNod*)Ref;
	}

	static void GetFidFromNod(asIScriptGeneric* Gen)
	{
		int TypeId = Gen->GetArgTypeId(0);
		asITypeInfo* Type = (TypeId & asTYPEID_MASK_OBJECT) ? Gen->GetEngine()->GetTypeInfoById(TypeId) : nullptr;
		if (!Type or not ClassNameToInfo.contains(Type->GetName()))
		{
			Gen->SetReturnAddress(nullptr);
			return;
		}
		CMwNod* Nod = NodFromVarArg(Gen->GetEngine(), Gen->GetArgAddress(0), TypeId);
		Gen->SetReturnAddress(Nod ? gTwinkie.TrackmaniaMgr.GetNodFid(Nod) : nullptr);
	}
	GECKO_EXPORT_FN_EX(s_Exports, "", "CSystemFidFile@ GetFidFromNod(const ?&in)", asFUNCTION(GetFidFromNod), asCALL_GENERIC);
	static CMwNod* CastNod(CMwNod* FromNod, CMwClassInfo* To)
	{
		CMwClassInfo* From = FromNod->MwGetClassInfo();

		while (From)
		{
			if (From->ClassID == To->ClassID) return FromNod;
			From = From->ParentClassInfo;
		}
		return nullptr;
	}

	void Caster(asIScriptGeneric* Script)
	{
		Script->SetReturnAddress(CastNod((CMwNod*)Script->GetObject(), (CMwClassInfo*)Script->GetAuxiliary()));
	}

	static size_t VirtualValueSize(CMwMemberInfo::EType Type)
	{
		using enum CMwMemberInfo::EType;

		switch (Type)
		{
		case BOOL:
		case INT:
		case INTRANGE:
		case NATURAL:
		case NATURALRANGE:
		case REAL:
		case REALRANGE:
		case ID:
			return sizeof(uint32_t);
		case VEC2:
			return sizeof(float) * 2;
		case COLOR:
		case VEC3:
			return sizeof(float) * 3;
		case VEC4:
			return sizeof(float) * 4;
		case ISO3:
			return sizeof(float) * 6;
		case ISO4:
			return sizeof(float) * 12;
#ifdef X64
		case INT2:
		case NAT2:
			return sizeof(uint32_t) * 2;
		case INT3:
		case NAT3:
			return sizeof(uint32_t) * 3;
#endif
		default:
			return 0;
		}
	}

	static size_t VirtualValueSize(const CMwMemberInfo* Member)
	{
		return VirtualValueSize(Member->GetType());
	}

	static size_t ReadVirtualValue(CMwNod* Nod, CMwMemberInfo* Member, uint8_t* Value)
	{
		size_t Size = VirtualValueSize(Member);
		if (const uint8_t* Source = gTwinkie.TrackmaniaMgr.ParamGet<uint8_t>(Nod, Member)) memcpy(Value, Source, Size);
		return Size;
	}

	struct ListType
	{
		CMwMemberInfo::EType Element = CMwMemberInfo::ACTION;
		bool IsBuffer = false;
	};

	static ListType GetListType(CMwMemberInfo::EType Type)
	{
		using enum CMwMemberInfo::EType;

		static constexpr CMwMemberInfo::EType Elements[] = {
			BOOL, CLASS, COLOR, INT, ISO4, ISO3, ID, NATURAL, REAL, STRING, STRINGINT, VEC2, VEC3, VEC4,
#ifdef X64
			INT2, INT3, NAT2, NAT3,
#endif
		};
		for (CMwMemberInfo::EType Element : Elements)
		{
			if ((int)Type == (int)Element + 1) return { Element, false };
			if ((int)Type == (int)Element + 2) return { Element, true };
		}
		return {};
	}

	static uint32_t ListElementSize(CMwMemberInfo::EType Element)
	{
		switch (Element)
		{
		case CMwMemberInfo::CLASS: return sizeof(CMwNod*);
		case CMwMemberInfo::STRING: return (uint32_t)CFastString::GetSize();
		case CMwMemberInfo::STRINGINT: return (uint32_t)CFastStringInt::GetSize();
		default: return (uint32_t)VirtualValueSize(Element);
		}
	}

	bool IsListView([[maybe_unused]] const CMwClassInfo* Class, [[maybe_unused]] const CMwMemberInfo* Member)
	{
#ifdef X86
		auto MayBeView = [](const CMwMemberInfo* Candidate)
		{
			return Candidate->MemberOffset <= 32767U
				and (TwinkTrackmania::GetMemberFlags(Candidate) & CMwMemberInfo::VIRTUAL_GET)
				and GetListType(Candidate->GetType()).Element != CMwMemberInfo::ACTION;
		};
		if (not MayBeView(Member)) return false;

		for (; Class; Class = Class->ParentClassInfo)
		{
			for (const CMwMemberInfo* Other : *Class)
			{
				if (Other != Member and Other->MemberOffset == Member->MemberOffset and MayBeView(Other)) return true;
			}
		}
#endif
		return false;
	}

#ifdef X86
	namespace ListViews
	{
		using ElementResult = TwinkTrackmania::VirtualGetResult<uint8_t>;

		static uint8_t* GetElement(CMwNod* Nod, CMwMemberInfo* Member, uint32_t Index, ElementResult& Result)
		{
			CMwStack Stack{};
			gTwinkie.TrackmaniaMgr.PushToStack(&Stack, Member);
			gTwinkie.TrackmaniaMgr.PushToStack(&Stack, Index);

			Result = {};
			Nod->VirtualParam_Get(&Stack, &Result);
			return Result.pReturnValue;
		}

		static bool FindStride(CMwNod* Nod, CMwMemberInfo* Member, ListView& List)
		{
			ElementResult Result;
			auto First = (uintptr_t)GetElement(Nod, Member, 0, Result);
			if (not First or First == (uintptr_t)Result.Storage) return false;

			if (List.Count == 1)
			{
				if (not BaseTypes::GameAllocator::IsPrivateMemory((const void*)First)) return false;
				List.Ptr = (void*)First;
				return true;
			}

			auto Last = (uintptr_t)GetElement(Nod, Member, List.Count - 1, Result);
			uintptr_t Span = Last - First;
			uintptr_t Stride = Span / (List.Count - 1);
			if (Last <= First or Stride < List.Stride or Stride * (List.Count - 1) != Span) return false;
			if (First - (uintptr_t)List.Ptr >= Stride) return false;

			List.Ptr = (void*)First;
			List.Stride = (uint32_t)Stride;
			return true;
		}

		static void CopyElements(CMwNod* Nod, CMwMemberInfo* Member, CMwMemberInfo::EType Element, ListView& List)
		{
			struct Copy
			{
				std::vector<std::unique_ptr<uint8_t[]>> Blocks;
				uint32_t Capacity = 0;
			};
			static thread_local std::unordered_map<const CMwMemberInfo*, Copy> Copies;

			Copy& Target = Copies[Member];
			if (List.Count > Target.Capacity)
			{
				Target.Capacity = (std::max)(List.Count, Target.Capacity * 2);
				Target.Blocks.push_back(std::make_unique<uint8_t[]>((size_t)Target.Capacity * List.Stride));
			}

			uint8_t* Values = Target.Blocks.back().get();
			memset(Values, 0, (size_t)List.Count * List.Stride);
			for (uint32_t Index = 0; Index < List.Count; Index++)
			{
				ElementResult Result;
				const uint8_t* Source = GetElement(Nod, Member, Index, Result);
				uint8_t* Slot = Values + (size_t)Index * List.Stride;

				if (Element == CMwMemberInfo::CLASS) memcpy(Slot, &Source, sizeof(Source));
				else if (Source) memcpy(Slot, Source, List.Stride);
			}
			List.Ptr = Values;
		}

		static void Getter(asIScriptGeneric* Script)
		{
			auto Array = new (Script->GetAddressOfReturnLocation()) BaseTypes::MwStridedArrayGen();
			ListView List;
			if (ReadList((CMwNod*)Script->GetObject(), (CMwMemberInfo*)Script->GetAuxiliary(), List)) *Array = { List.Ptr, List.Stride, List.Count };
		}

		static void Register(asIScriptEngine* Engine, CMwClassInfo* Class, CMwMemberInfo* Member)
		{
			CMwMemberInfo::EType Element = GetListType(Member->GetType()).Element;
			std::string ElementName = Element == CMwMemberInfo::CLASS
				? ((CMwMemberInfoClassArray*)Member)->GetArrayClassInfo()->GetName() + "@"
				: std::string(g_MemberTypeSignatures[Element]);

			Engine->RegisterObjectMethod(
				Class->GetName().c_str(),
				std::format("MwStridedArray<{}> get_{}() property", ElementName, Member->GetName()).c_str(),
				asFUNCTION(Getter),
				asCALL_GENERIC,
				Member
			);
		}
	}
#endif

	bool ReadList(CMwNod* Nod, CMwMemberInfo* Member, ListView& List)
	{
		List = {};
		if (not Nod or not Member) return false;

		ListType Type = GetListType(Member->GetType());
		uint32_t ElementSize = ListElementSize(Type.Element);
		if (not ElementSize) return false;

		auto Storage = gTwinkie.TrackmaniaMgr.ParamGet<uint8_t>(Nod, Member);
		if (not Storage) return false;

		if (Type.IsBuffer) List = { ((CFastBufferGen*)Storage)->Ptr, ((CFastBufferGen*)Storage)->Size, ElementSize };
		else List = { ((CFastArrayGen*)Storage)->Ptr, ((CFastArrayGen*)Storage)->Size, ElementSize };

		if (not List.Ptr) List.Count = 0;
#ifdef X86
		if (not List.Count or not IsListView(Nod->MwGetClassInfo(), Member)) return true;
		if (Type.Element != CMwMemberInfo::CLASS and ListViews::FindStride(Nod, Member, List)) return true;
		if (Type.Element == CMwMemberInfo::STRING or Type.Element == CMwMemberInfo::STRINGINT)
		{
			List = {};
			return false;
		}
		ListViews::CopyElements(Nod, Member, Type.Element, List);
#endif
		return true;
	}

	static bool WriteVirtualValue(CMwNod* Nod, CMwMemberInfo* Member, void* Value)
	{
		CMwStack Stack{};
		gTwinkie.TrackmaniaMgr.PushToStack(&Stack, Member);
		return not Nod->VirtualParam_Set(&Stack, Value);
	}

	void VirtualGetAs(asIScriptGeneric* Script)
	{
		using enum CMwMemberInfo::EType;

		CMwNod* Nod = (CMwNod*)Script->GetObject();
		CMwMemberInfo* Member = (CMwMemberInfo*)Script->GetAuxiliary();

		if (Member->GetType() == CLASS)
		{
			Script->SetReturnAddress(gTwinkie.TrackmaniaMgr.ParamGet<CMwNod*>(Nod, Member));
			return;
		}

		alignas(16) uint8_t Value[64] = {};
		size_t Size = ReadVirtualValue(Nod, Member, Value);

		switch (Member->GetType())
		{
		case BOOL:
			Script->SetReturnByte(*(const uint32_t*)Value != 0);
			break;
		case REAL:
		case REALRANGE:
			Script->SetReturnFloat(*(const float*)Value);
			break;
		case INT:
		case INTRANGE:
		case NATURAL:
		case NATURALRANGE:
			Script->SetReturnDWord(*(const uint32_t*)Value);
			break;
		default:
			if (Size) memcpy(Script->GetAddressOfReturnLocation(), Value, Size);
			break;
		}
	}

	void VirtualSetAs(asIScriptGeneric* Script)
	{
		using enum CMwMemberInfo::EType;

		CMwNod* Nod = (CMwNod*)Script->GetObject();
		CMwMemberInfo* Member = (CMwMemberInfo*)Script->GetAuxiliary();

		uint32_t Bool = 0;
		void* Value = nullptr;
		switch (Member->GetType())
		{
		case CLASS:
			Value = Script->GetArgObject(0);
			break;
		case BOOL:
			Bool = *(bool*)Script->GetAddressOfArg(0) ? 1 : 0;
			Value = &Bool;
			break;
		default:
			Value = (Script->GetArgTypeId(0) & asTYPEID_MASK_OBJECT) ? Script->GetArgObject(0) : Script->GetAddressOfArg(0);
			break;
		}

		WriteVirtualValue(Nod, Member, Value);
	}

	static std::string VirtualSetType(CMwMemberInfo* Member)
	{
		using enum CMwMemberInfo::EType;

		switch (Member->GetType())
		{
		case CLASS: return std::format("{}@", ((CMwMemberInfoClass*)Member)->GetClassInfo()->GetName());
		case BOOL: return "bool";
		case INT:
		case INTRANGE: return "int";
		case NATURAL:
		case NATURALRANGE: return "uint";
		case REAL:
		case REALRANGE: return "float";
		case COLOR:
		case VEC3: return "vec3";
		case VEC2: return "vec2";
		case VEC4: return "vec4";
		case ISO3: return "iso3";
		case ISO4: return "iso4";
#ifdef X64
		case INT2: return "int2";
		case INT3: return "int3";
		case NAT2: return "nat2";
		case NAT3: return "nat3";
#endif
		case ID: return "MwId";
		default: return {};
		}
	}

	static std::unordered_map<std::string, asITypeInfo*> s_TypeCache;

	static asITypeInfo* FindClassType(asIScriptEngine* Engine, const std::string& Name)
	{
		if (auto It = s_TypeCache.find(Name); It != s_TypeCache.end()) return It->second;
		asITypeInfo* Type = Engine->GetTypeInfoByName(Name.c_str());
		if (Type) s_TypeCache.emplace(Name, Type);
		return Type;
	}

	struct ClassScope
	{
		asITypeInfo* Type = nullptr;
		std::unordered_set<std::string> Properties;
		std::unordered_set<std::string> Methods;
		asUINT PropertyCount = 0;
		asUINT MethodCount = 0;

		explicit ClassScope(asITypeInfo* TypeInfo) : Type(TypeInfo) { Sync(); }

		void Sync()
		{
			if (!Type) return;
			for (; PropertyCount < Type->GetPropertyCount(); PropertyCount++)
			{
				const char* Name = nullptr;
				Type->GetProperty(PropertyCount, &Name);
				if (Name) Properties.insert(Name);
			}
			for (; MethodCount < Type->GetMethodCount(); MethodCount++)
			{
				Methods.insert(Type->GetMethodByIndex(MethodCount)->GetName());
			}
		}

		bool HasProperty(const std::string& Name) const { return Properties.contains(Name); }
		bool HasMethod(const std::string& Name) const { return Methods.contains(Name); }
		bool HasMethodDecl(const std::string& Name, const std::string& Decl) const { return HasMethod(Name) && Type->GetMethodByDecl(Decl.c_str()); }
	};

	static void RegisterVirtualSetter(asIScriptEngine* Engine, CMwClassInfo* Class, CMwMemberInfo* Member, const ClassScope& Scope)
	{
		std::string Type = VirtualSetType(Member);
		if (Type.empty() || !Scope.Type) return;

		std::string Decl = std::format("void set_{}({} value) property", Member->GetName(), Type);
		if (Scope.HasMethodDecl(std::string("set_") + Member->GetName(), Decl)) return;

		Engine->RegisterObjectMethod(Class->GetName().c_str(), Decl.c_str(), asFUNCTION(VirtualSetAs), asCALL_GENERIC, Member);
	}

	void CasterNonPersistent(asIScriptGeneric* Script)
	{
		Script->SetReturnAddress(nullptr);
	}

	namespace GameStrings
	{
		template<typename StrT> struct Traits;
		template<> struct Traits<CFastString> { using Script = std::string; static constexpr const char* Name = "string"; };
		template<> struct Traits<CFastStringInt> { using Script = std::wstring; static constexpr const char* Name = "wstring"; };
		template<typename StrT> using ScriptT = typename Traits<StrT>::Script;


		static std::string Read(const CFastString& Str)
		{
			const char* CStr = Str.GetCStr();
			if (!CStr) return {};
#ifdef X86
			if (IsGame(EGame::Trackmania1)) return std::string(CStr, strnlen(CStr, Str.GetLength() + 1));
#endif
			return std::string(CStr, Str.GetLength());
		}

		static std::wstring Read(const CFastStringInt& Str)
		{
			if (!Str.GetCStr()) return {};
			return std::wstring(Str.GetCStr(), Str.GetLength());
		}

		template<typename StrT>
		static uintptr_t SetLengthFn()
		{
			constexpr bool Wide = not std::is_same_v<StrT, CFastString>;
#ifdef X64
			static const std::vector<const char*> NarrowSigs = { "48 89 5C 24 08 57 48 83 EC 20 48 8B F9 8B DA 3B 51 08 74 ?? 45 33 C9 8B D3 45 8D 41 01 E8 ?? ?? ?? ?? 48 8B 07 C6 04 03 00 89 5F 08" };
			static const std::vector<const char*> WideSigs = { "48 89 5C 24 08 57 48 83 EC 20 48 8B F9 8B DA 3B 51 08 74 ?? 45 33 C9 8B D3 45 8D 41 01 E8 ?? ?? ?? ?? 48 8B 07 33 C9 66 89 0C 58 89 5F 08" };
#else
			static const std::vector<const char*> NarrowSigs = IsGame(EGame::Trackmania1)
				? std::vector<const char*>{ "8B 44 24 04 53 55 8B E9 8D 58 01 3B 5D 04 56 57 74 ?? 8B 4D 08 51 E8 ?? ?? ?? ?? 33 C0 83 C4 04 3B D8 89 45 08 89 45 04 74 ?? 53 89 5D 04 E8 ?? ?? ?? ?? 83 C4 04 89 45 08" }
				: std::vector<const char*>{
					"53 56 8B 74 24 0C 57 8B F9 8B 1F 3B F3 74 ?? 6A 00 6A 01 56 E8 ?? ?? ?? ?? 8B 47 04 C6 04 06 00 89 37",
					"53 56 8B F1 8B ?? 57 8B 7C 24 10 3B FB 74 ?? 6A 00 6A 01 57 E8 ?? ?? ?? ?? 8B 46 04 C6 04 07 00 89 3E",
				};
			static const std::vector<const char*> WideSigs = IsGame(EGame::Trackmania1)
				? std::vector<const char*>{}
				: std::vector<const char*>{ "53 56 8B 74 24 0C 57 8B F9 8B 1F 3B F3 74 ?? 6A 00 6A 01 56 E8 ?? ?? ?? ?? 8B 47 04 66 C7 04 70 00 00 89 37" };
#endif
			static const uintptr_t Fn = []
			{
				for (const char* Sig : Wide ? WideSigs : NarrowSigs)
				{
					if (uintptr_t Found = gTwinkie.TrackmaniaMgr.SigScan(Sig)) return Found;
				}
				return (uintptr_t)0;
			}();
			return Fn;
		}

		template<typename StrT>
		static bool Assign(StrT* Str, const ScriptT<StrT>& Value)
		{
			using CharT = typename ScriptT<StrT>::value_type;
			uintptr_t Fn = SetLengthFn<StrT>();
			if (!Fn) return false;
#ifdef X86
			if (IsGame(EGame::Trackmania1))
			{
				((void(__thiscall*)(StrT*, uint32_t, const CharT*))Fn)(Str, (uint32_t)Value.size(), Value.data());
				return true;
			}
#endif
			if (!Str->GetCStr()) return false;
#ifdef X86
			((void(__thiscall*)(StrT*, uint32_t, int, int))Fn)(Str, (uint32_t)Value.size(), 0, 0);
#else
			((void(*)(StrT*, uint32_t))Fn)(Str, (uint32_t)Value.size());
#endif
			memcpy((CharT*)Str->GetCStr(), Value.data(), Value.size() * sizeof(CharT));
			return true;
		}

		template<typename StrT>
		static ScriptT<StrT> Get(CMwNod* Nod, CMwMemberInfo* Member)
		{
			if (!TwinkTrackmania::IsVirtualGet(Member)) return Read(*(const StrT*)((uintptr_t)Nod + Member->MemberOffset));

			struct
			{
				StrT* pReturnValue = nullptr;
				StrT Storage{};
			} Result;

			CMwStack Stack{};
			gTwinkie.TrackmaniaMgr.PushToStack(&Stack, Member);
			Nod->VirtualParam_Get(&Stack, &Result);

			return Result.pReturnValue ? Read(*Result.pReturnValue) : ScriptT<StrT>();
		}

		template<typename StrT>
		static bool VirtualSet(CMwNod* Nod, CMwMemberInfo* Member, const ScriptT<StrT>& Value)
		{
			ScriptT<StrT> Copy = Value;
			StrT Str{};
			Str.Set(Copy.data(), (uint32_t)Copy.size());
			CMwStack Stack{};
			gTwinkie.TrackmaniaMgr.PushToStack(&Stack, Member);
			return !Nod->VirtualParam_Set(&Stack, &Str);
		}

		template<typename StrT>
		static bool Set(CMwNod* Nod, CMwMemberInfo* Member, const ScriptT<StrT>& Value)
		{
			if (TwinkTrackmania::IsVirtualSet(Member) || !SetLengthFn<StrT>()) return VirtualSet<StrT>(Nod, Member, Value);
			return Assign((StrT*)((uintptr_t)Nod + Member->MemberOffset), Value);
		}

		template<typename StrT>
		static void Getter(asIScriptGeneric* Gen)
		{
			auto Nod = (CMwNod*)Gen->GetObject();
			auto Member = (CMwMemberInfo*)Gen->GetAuxiliary();
			new (Gen->GetAddressOfReturnLocation()) ScriptT<StrT>(Get<StrT>(Nod, Member));
		}

		template<typename StrT>
		static void Setter(asIScriptGeneric* Gen)
		{
			auto Nod = (CMwNod*)Gen->GetObject();
			auto Member = (CMwMemberInfo*)Gen->GetAuxiliary();
			Set<StrT>(Nod, Member, *(const ScriptT<StrT>*)Gen->GetArgObject(0));
		}

		template<typename StrT>
		static void Register(asIScriptEngine* Engine, CMwClassInfo* Class, CMwMemberInfo* Member, const ClassScope& Scope)
		{
			if (!Scope.Type) return;

			std::string Name = Member->GetName();
			std::string GetDecl = std::format("{} get_{}() property", Traits<StrT>::Name, Name);
			if (!Scope.HasMethodDecl("get_" + Name, GetDecl))
			{
				Engine->RegisterObjectMethod(Class->GetName().c_str(), GetDecl.c_str(), asFUNCTION(Getter<StrT>), asCALL_GENERIC, Member);
			}

			std::string SetDecl = std::format("void set_{}(const {}&in) property", Name, Traits<StrT>::Name);
			if (!Scope.HasMethodDecl("set_" + Name, SetDecl))
			{
				Engine->RegisterObjectMethod(Class->GetName().c_str(), SetDecl.c_str(), asFUNCTION(Setter<StrT>), asCALL_GENERIC, Member);
			}
		}

		static void Register(asIScriptEngine* Engine, CMwClassInfo* Class, CMwMemberInfo* Member, const ClassScope& Scope)
		{
			if (Member->GetType() == CMwMemberInfo::STRINGINT) Register<CFastStringInt>(Engine, Class, Member, Scope);
			else Register<CFastString>(Engine, Class, Member, Scope);
		}

		template<typename ArrayT, typename StrT>
		static StrT* Element(asIScriptGeneric* Gen)
		{
			auto Array = (ArrayT*)Gen->GetObject();
			uint32_t Idx = Gen->GetArgDWord(0);
			if constexpr (std::is_same_v<ArrayT, BaseTypes::MwStridedArrayGen>)
			{
				return Array->Ptr && Idx < Array->Count ? (StrT*)((uint8_t*)Array->Ptr + (size_t)Idx * Array->Stride) : nullptr;
			}
			else
			{
				return Array->Ptr && Idx < Array->Size ? (StrT*)((uint8_t*)Array->Ptr + Idx * StrT::GetSize()) : nullptr;
			}
		}

		template<typename ArrayT, typename StrT>
		static void ArrayGet(asIScriptGeneric* Gen)
		{
			StrT* Str = Element<ArrayT, StrT>(Gen);
			new (Gen->GetAddressOfReturnLocation()) ScriptT<StrT>(Str ? Read(*Str) : ScriptT<StrT>());
		}

		template<typename ArrayT, typename StrT>
		static void ArraySet(asIScriptGeneric* Gen)
		{
			if (StrT* Str = Element<ArrayT, StrT>(Gen)) Assign(Str, *(const ScriptT<StrT>*)Gen->GetArgObject(1));
		}

		template<typename ArrayT>
		static void ArrayLength(asIScriptGeneric* Gen)
		{
			auto Array = (ArrayT*)Gen->GetObject();
			if constexpr (std::is_same_v<ArrayT, BaseTypes::MwStridedArrayGen>) Gen->SetReturnDWord(Array->Count);
			else Gen->SetReturnDWord(Array->Size);
		}

		static void ArrayConstruct(asIScriptGeneric* Gen) { new (Gen->GetObject()) CFastArrayGen(); }
		static void ArrayDestruct(asIScriptGeneric*) {}
		static void BufferConstruct(asIScriptGeneric* Gen) { new (Gen->GetObject()) CFastBufferGen(); }
#ifdef X86
		static void StridedConstruct(asIScriptGeneric* Gen) { new (Gen->GetObject()) BaseTypes::MwStridedArrayGen(); }
#endif

		template<typename ArrayT, typename StrT>
		static void RegisterArrayMethods(asIScriptEngine* Engine, const std::string& Name)
		{
			Engine->RegisterObjectMethod(Name.c_str(), std::format("{} get_opIndex(uint index) const property", Traits<StrT>::Name).c_str(), asFUNCTION((ArrayGet<ArrayT, StrT>)), asCALL_GENERIC);
			Engine->RegisterObjectMethod(Name.c_str(), std::format("void set_opIndex(uint index, const {}&in) property", Traits<StrT>::Name).c_str(), asFUNCTION((ArraySet<ArrayT, StrT>)), asCALL_GENERIC);
			Engine->RegisterObjectMethod(Name.c_str(), "const uint get_Length() property", asFUNCTION(ArrayLength<ArrayT>), asCALL_GENERIC);
		}

		template<typename StrT>
		static void RegisterArrays(asIScriptEngine* Engine)
		{
			std::string ArrayName = std::format("MwFastArray<{}>", Traits<StrT>::Name);
			Engine->RegisterObjectType(ArrayName.c_str(), sizeof(CFastArrayGen), asOBJ_VALUE | asOBJ_APP_CLASS_CD);
			Engine->RegisterObjectBehaviour(ArrayName.c_str(), asBEHAVE_CONSTRUCT, "void f()", asFUNCTION(ArrayConstruct), asCALL_GENERIC);
			Engine->RegisterObjectBehaviour(ArrayName.c_str(), asBEHAVE_DESTRUCT, "void f()", asFUNCTION(ArrayDestruct), asCALL_GENERIC);
			RegisterArrayMethods<CFastArrayGen, StrT>(Engine, ArrayName);

			std::string BufferName = std::format("MwFastBuffer<{}>", Traits<StrT>::Name);
			Engine->RegisterObjectType(BufferName.c_str(), sizeof(CFastBufferGen), asOBJ_VALUE | asOBJ_APP_CLASS_CD);
			Engine->RegisterObjectBehaviour(BufferName.c_str(), asBEHAVE_CONSTRUCT, "void f()", asFUNCTION(BufferConstruct), asCALL_GENERIC);
			Engine->RegisterObjectBehaviour(BufferName.c_str(), asBEHAVE_DESTRUCT, "void f()", asFUNCTION(ArrayDestruct), asCALL_GENERIC);
			RegisterArrayMethods<CFastBufferGen, StrT>(Engine, BufferName);

#ifdef X86
			std::string StridedName = std::format("MwStridedArray<{}>", Traits<StrT>::Name);
			Engine->RegisterObjectType(StridedName.c_str(), sizeof(BaseTypes::MwStridedArrayGen), asOBJ_VALUE | asOBJ_APP_CLASS_CD);
			Engine->RegisterObjectBehaviour(StridedName.c_str(), asBEHAVE_CONSTRUCT, "void f()", asFUNCTION(StridedConstruct), asCALL_GENERIC);
			Engine->RegisterObjectBehaviour(StridedName.c_str(), asBEHAVE_DESTRUCT, "void f()", asFUNCTION(ArrayDestruct), asCALL_GENERIC);
			Engine->RegisterObjectMethod(StridedName.c_str(), std::format("{0}& opAssign(const {0}&in)", StridedName).c_str(), asFUNCTION(BaseTypes::StridedArray_opAssign), asCALL_GENERIC);
			RegisterArrayMethods<BaseTypes::MwStridedArrayGen, StrT>(Engine, StridedName);
#endif
		}
	}

	namespace ConstStrings
	{
		static void StringFromConst(asIScriptGeneric* Gen)
		{
			new (Gen->GetObject()) std::string(GameStrings::Read(*(const CFastString*)Gen->GetArgAddress(0)));
		}

		static void StringFromConstInt(asIScriptGeneric* Gen)
		{
			std::wstring Wide = GameStrings::Read(*(const CFastStringInt*)Gen->GetArgAddress(0));
			int Size = WideCharToMultiByte(CP_UTF8, 0, Wide.data(), (int)Wide.size(), nullptr, 0, nullptr, nullptr);
			std::string Narrow((size_t)(Size > 0 ? Size : 0), '\0');
			if (Size > 0) WideCharToMultiByte(CP_UTF8, 0, Wide.data(), (int)Wide.size(), Narrow.data(), Size, nullptr, nullptr);
			new (Gen->GetObject()) std::string(std::move(Narrow));
		}

		static void WStringFromConstInt(asIScriptGeneric* Gen)
		{
			new (Gen->GetObject()) std::wstring(GameStrings::Read(*(const CFastStringInt*)Gen->GetArgAddress(0)));
		}

		/*
		!CompatMeta
		for     Global
		with    string(const SConstString&in)
		with    string(const SConstStringInt&in)
		being   behavior
		of      string
		declare full
		since   v1.0.0
		!CompatMeta
		*/
		/*
		!CompatMeta
		for     Global
		with    wstring(const SConstStringInt&in)
		being   behavior
		of      wstring
		declare full
		since   v1.0.0
		!CompatMeta
		*/
		static void Register(asIScriptEngine* Engine)
		{
			Engine->RegisterObjectType("SConstString", sizeof(CFastString), asOBJ_VALUE | asOBJ_POD | asOBJ_APP_CLASS);
			Engine->RegisterObjectType("SConstStringInt", sizeof(CFastStringInt), asOBJ_VALUE | asOBJ_POD | asOBJ_APP_CLASS);
			Engine->RegisterObjectBehaviour("string", asBEHAVE_CONSTRUCT, "void f(const SConstString&in)", asFUNCTION(StringFromConst), asCALL_GENERIC);
			Engine->RegisterObjectBehaviour("string", asBEHAVE_CONSTRUCT, "void f(const SConstStringInt&in)", asFUNCTION(StringFromConstInt), asCALL_GENERIC);
			Engine->RegisterObjectBehaviour("wstring", asBEHAVE_CONSTRUCT, "void f(const SConstStringInt&in)", asFUNCTION(WStringFromConstInt), asCALL_GENERIC);
		}
	}

	std::string ReadGameString(const CFastString& Str)
	{
		return GameStrings::Read(Str);
	}

	bool AssignGameString(CFastString* Str, const std::string& Value)
	{
		return GameStrings::Assign(Str, Value);
	}

	std::wstring ReadGameWString(const CFastStringInt& Str)
	{
		return GameStrings::Read(Str);
	}

	bool AssignGameWString(CFastStringInt* Str, const std::wstring& Value)
	{
		return GameStrings::Assign(Str, Value);
	}

	bool SetMemberString(CMwNod* Nod, CMwMemberInfo* Member, const std::string& Value)
	{
		return Nod and Member and GameStrings::Set<CFastString>(Nod, Member, Value);
	}

	bool SetMemberWString(CMwNod* Nod, CMwMemberInfo* Member, const std::wstring& Value)
	{
		return Nod and Member and GameStrings::Set<CFastStringInt>(Nod, Member, Value);
	}

	std::wstring FromUtf8(const std::string& Str)
	{
		if (Str.empty()) return {};
		int Size = MultiByteToWideChar(CP_UTF8, 0, Str.data(), (int)Str.size(), nullptr, 0);
		std::wstring Wide((size_t)(Size > 0 ? Size : 0), L'\0');
		if (Size > 0) MultiByteToWideChar(CP_UTF8, 0, Str.data(), (int)Str.size(), Wide.data(), Size);
		return Wide;
	}

	std::string ToUtf8(const std::wstring& Str)
	{
		if (Str.empty()) return {};
		int Size = WideCharToMultiByte(CP_UTF8, 0, Str.data(), (int)Str.size(), nullptr, 0, nullptr, nullptr);
		std::string Out((size_t)(Size > 0 ? Size : 0), '\0');
		if (Size > 0) WideCharToMultiByte(CP_UTF8, 0, Str.data(), (int)Str.size(), Out.data(), Size, nullptr, nullptr);
		return Out;
	}

	CMwMemberInfo* FindNodMember(CMwNod* Nod, std::string_view Name)
	{
		if (!TwinkTrackmania::IsNodKindOf(Nod, "CMwNod")) return nullptr;
		for (CMwClassInfo* Class = Nod->MwGetClassInfo(); Class; Class = Class->ParentClassInfo)
		{
			for (CMwMemberInfo* Member : *Class)
			{
				if (Member and Member->MemberName and Name == Member->MemberName) return Member;
			}
		}
		return nullptr;
	}

	std::wstring ReadNodText(CMwNod* Nod, std::string_view MemberName)
	{
		CMwMemberInfo* Member = FindNodMember(Nod, MemberName);
		if (!Member) return {};

		auto Storage = (const void*)gTwinkie.TrackmaniaMgr.ParamGet<uintptr_t>(Nod, Member);
		if (!Storage) return {};

		switch (Member->GetType())
		{
		case CMwMemberInfo::STRINGINT: return GameStrings::Read(*(const CFastStringInt*)Storage);
		case CMwMemberInfo::STRING: return FromUtf8(GameStrings::Read(*(const CFastString*)Storage));
		case CMwMemberInfo::ID: return FromUtf8(gTwinkie.TrackmaniaMgr.GetMwIdName(*(const uint32_t*)Storage));
		default: return {};
		}
	}

	namespace MwIds
	{
		static void Construct(uint32_t* Self) { *Self = 0xFFFFFFFF; }
		static void ConstructValue(uint32_t Value, uint32_t* Self) { *Self = Value; }
		static void ConstructCopy(const uint32_t& Other, uint32_t* Self) { *Self = Other; }
		static bool Equals(const uint32_t& Other, const uint32_t* Self) { return *Self == Other; }

		static std::string GetName(const uint32_t* Self)
		{
			return gTwinkie.TrackmaniaMgr.GetMwIdName(*Self);
		}

		static void SetName(const std::string& Name, uint32_t* Self)
		{
			gTwinkie.TrackmaniaMgr.SetMwIdName(*Self, Name);
		}

		static bool IsValid(const uint32_t* Self)
		{
			return gTwinkie.TrackmaniaMgr.IsMwIdValid(*Self);
		}

		static void Register(asIScriptEngine* Engine)
		{
			/*
			!CompatMeta
			for     Global
			with    ~MwId()
			with    MwId()
			with    MwId(const MwId&in)
			with    MwId(uint)
			being   behavior
			of      MwId
			declare full
			since   v1.0.0
			!CompatMeta
			*/
			Engine->RegisterObjectType("MwId", sizeof(uint32_t), asOBJ_VALUE | asOBJ_POD | asOBJ_APP_PRIMITIVE);
			Engine->RegisterObjectBehaviour("MwId", asBEHAVE_CONSTRUCT, "void f()", asFUNCTION(Construct), asCALL_CDECL_OBJLAST);
			Engine->RegisterObjectBehaviour("MwId", asBEHAVE_CONSTRUCT, "void f(const MwId&in)", asFUNCTION(ConstructCopy), asCALL_CDECL_OBJLAST);
			Engine->RegisterObjectBehaviour("MwId", asBEHAVE_CONSTRUCT, "void f(uint)", asFUNCTION(ConstructValue), asCALL_CDECL_OBJLAST);

			/*
			!CompatMeta
			for     Global
			with    uint Value
			being   prop
			of      MwId
			declare full
			since   v1.0.0
			!CompatMeta
			*/
			Engine->RegisterObjectProperty("MwId", "uint Value", 0);

			/*
			!CompatMeta
			for     Global
			with    bool opEquals(const MwId&in)
			as      bool opEquals(const MwId&in) const
			being   method
			of      MwId
			declare full
			since   v1.0.0
			!CompatMeta
			*/
			Engine->RegisterObjectMethod("MwId", "bool opEquals(const MwId&in) const", asFUNCTION(Equals), asCALL_CDECL_OBJLAST);

			/*
			!CompatMeta
			for     Global
			with    string GetName() const
			with    void SetName(const string&in)
			being   method
			of      MwId
			declare full
			since   v1.0.0
			!CompatMeta
			*/
			Engine->RegisterObjectMethod("MwId", "string GetName() const", asFUNCTION(GetName), asCALL_CDECL_OBJLAST);
			Engine->RegisterObjectMethod("MwId", "void SetName(const string&in)", asFUNCTION(SetName), asCALL_CDECL_OBJLAST);
			/*
			!CompatMeta
			for     Global
			with    bool IsValid() const
			being   method
			of      MwId
			declare added
			reason  Checks whether a named ID resolves to a name in the game's name table, or whether any other ID isn't an internal error
			since   v1.0.0
			!CompatMeta
			*/
			Engine->RegisterObjectMethod("MwId", "bool IsValid() const", asFUNCTION(IsValid), asCALL_CDECL_OBJLAST);
		}
	}

	namespace RgbaColors
	{
		struct RGBAColor
		{
			uint8_t r = 0;
			uint8_t g = 0;
			uint8_t b = 0;
			uint8_t a = 0;
		};
		static_assert(sizeof(RGBAColor) == 4);

		static uint8_t ToChannel(float Value)
		{
			float Scaled = Value * 255.0f;
			int32_t Whole = Scaled >= -2147483648.0f and Scaled < 2147483648.0f ? (int32_t)Scaled : INT32_MIN;
			return (uint8_t)Whole;
		}

		static void Construct(RGBAColor* Self) { new (Self) RGBAColor(); }
		static void ConstructCopy(const RGBAColor& Other, RGBAColor* Self) { new (Self) RGBAColor(Other); }
		static void ConstructVec3(const Math::vec3& Color, RGBAColor* Self) { new (Self) RGBAColor{ ToChannel(Color.x), ToChannel(Color.y), ToChannel(Color.z), 255 }; }
		static void ConstructVec4(const Math::vec4& Color, RGBAColor* Self) { new (Self) RGBAColor{ ToChannel(Color.x), ToChannel(Color.y), ToChannel(Color.z), ToChannel(Color.w) }; }
		static void Destruct(RGBAColor*) {}
		static RGBAColor& Assign(const RGBAColor& Other, RGBAColor* Self) { return *Self = Other; }
		static Math::vec3 ToVec3(const RGBAColor* Self) { return { Self->r / 255.0f, Self->g / 255.0f, Self->b / 255.0f }; }
		static Math::vec4 ToVec4(const RGBAColor* Self) { return { Self->r / 255.0f, Self->g / 255.0f, Self->b / 255.0f, Self->a / 255.0f }; }

		static void Register(asIScriptEngine* Engine)
		{
			/*
			!CompatMeta
			for     Global
			with    ~RGBAColor()
			with    RGBAColor()
			with    RGBAColor(const RGBAColor&in)
			with    RGBAColor(const vec3&in)
			with    RGBAColor(const vec4&in)
			being   behavior
			of      RGBAColor
			declare full
			since   v1.0.0
			!CompatMeta
			*/
			Engine->RegisterObjectType("RGBAColor", sizeof(RGBAColor), asOBJ_VALUE | asOBJ_APP_CLASS_CDAK | asOBJ_APP_CLASS_ALLINTS);
			Engine->RegisterObjectBehaviour("RGBAColor", asBEHAVE_CONSTRUCT, "void f()", asFUNCTION(Construct), asCALL_CDECL_OBJLAST);
			Engine->RegisterObjectBehaviour("RGBAColor", asBEHAVE_CONSTRUCT, "void f(const RGBAColor&in)", asFUNCTION(ConstructCopy), asCALL_CDECL_OBJLAST);
			Engine->RegisterObjectBehaviour("RGBAColor", asBEHAVE_CONSTRUCT, "void f(const vec3&in)", asFUNCTION(ConstructVec3), asCALL_CDECL_OBJLAST);
			Engine->RegisterObjectBehaviour("RGBAColor", asBEHAVE_CONSTRUCT, "void f(const vec4&in)", asFUNCTION(ConstructVec4), asCALL_CDECL_OBJLAST);
			Engine->RegisterObjectBehaviour("RGBAColor", asBEHAVE_DESTRUCT, "void f()", asFUNCTION(Destruct), asCALL_CDECL_OBJLAST);

			/*
			!CompatMeta
			for     Global
			with    RGBAColor& opAssign(const RGBAColor&in)
			with    vec3 ToVec3()
			with    vec4 ToVec4()
			being   method
			of      RGBAColor
			declare full
			since   v1.0.0
			!CompatMeta
			*/
			Engine->RegisterObjectMethod("RGBAColor", "RGBAColor& opAssign(const RGBAColor&in)", asFUNCTION(Assign), asCALL_CDECL_OBJLAST);
			Engine->RegisterObjectMethod("RGBAColor", "vec3 ToVec3() const", asFUNCTION(ToVec3), asCALL_CDECL_OBJLAST);
			Engine->RegisterObjectMethod("RGBAColor", "vec4 ToVec4() const", asFUNCTION(ToVec4), asCALL_CDECL_OBJLAST);

			/*
			!CompatMeta
			for     Global
			with    uint8 r
			with    uint8 g
			with    uint8 b
			with    uint8 a
			with    uint rgba
			being   prop
			of      RGBAColor
			declare full
			since   v1.0.0
			!CompatMeta
			*/
			Engine->RegisterObjectProperty("RGBAColor", "uint8 r", asOFFSET(RGBAColor, r));
			Engine->RegisterObjectProperty("RGBAColor", "uint8 g", asOFFSET(RGBAColor, g));
			Engine->RegisterObjectProperty("RGBAColor", "uint8 b", asOFFSET(RGBAColor, b));
			Engine->RegisterObjectProperty("RGBAColor", "uint8 a", asOFFSET(RGBAColor, a));
			Engine->RegisterObjectProperty("RGBAColor", "uint rgba", 0);
		}
	}

	namespace DataRefs
	{
		static constexpr size_t FilenameOffset = 8;

		static CFastStringInt* Filename(void* Self)
		{
			return (CFastStringInt*)((uintptr_t)Self + FilenameOffset);
		}

		static std::wstring GetFilename(void* Self)
		{
			return GameStrings::Read(*Filename(Self));
		}

		static void SetFilename(const std::wstring& Value, void* Self)
		{
			GameStrings::Assign(Filename(Self), Value);
		}

		static void Register(asIScriptEngine* Engine)
		{
			Engine->RegisterObjectType("DataRef", 0, asOBJ_REF | asOBJ_NOCOUNT);

			/*
			!CompatMeta
			for     Global
			with    wstring Filename
			as      wstring Filename
			being   prop
			of      DataRef
			declare full
			since   v1.0.0
			!CompatMeta
			*/
			Engine->RegisterObjectMethod("DataRef", "wstring get_Filename() const property", asFUNCTION(GetFilename), asCALL_CDECL_OBJLAST);
			Engine->RegisterObjectMethod("DataRef", "void set_Filename(const wstring&in) property", asFUNCTION(SetFilename), asCALL_CDECL_OBJLAST);
		}
	}

	namespace Procs
	{
		struct ParamBinding
		{
			CMwStack::ItemType Type;
			bool In;
			bool Out;
			int ArgIdx;
		};

		struct Binding
		{
			CMwMemberInfo* Proc;
			std::vector<ParamBinding> Params;
			int ReturnIdx = -1;
		};

		static std::vector<std::unique_ptr<Binding>> s_Bindings;

		static const char* ValueTypeName(CMwStack::ItemType Type)
		{
			switch (Type)
			{
			case CMwStack::ITEM_BOOL: return "bool";
			case CMwStack::ITEM_ENUM:
			case CMwStack::ITEM_UINT: return "uint";
			case CMwStack::ITEM_INT: return "int";
			case CMwStack::ITEM_FLOAT: return "float";
			case CMwStack::ITEM_VEC2: return "vec2";
			case CMwStack::ITEM_VEC3: return "vec3";
			case CMwStack::ITEM_ISO4: return "iso4";
			case CMwStack::ITEM_STRING: return "string";
#ifdef X64
			case CMwStack::ITEM_INT2: return "int2";
			case CMwStack::ITEM_INT3: return "int3";
			case CMwStack::ITEM_UINT3: return "nat3";
			case CMwStack::ITEM_WSTRING: return "wstring";
			case CMwStack::ITEM_ID: return "MwId";
#endif
			default: return nullptr;
			}
		}

		static size_t PodSize(CMwStack::ItemType Type)
		{
			switch (Type)
			{
			case CMwStack::ITEM_VEC2: return sizeof(float) * 2;
			case CMwStack::ITEM_VEC3: return sizeof(float) * 3;
			case CMwStack::ITEM_ISO4: return sizeof(float) * 12;
#ifdef X64
			case CMwStack::ITEM_INT2: return sizeof(int32_t) * 2;
			case CMwStack::ITEM_INT3:
			case CMwStack::ITEM_UINT3: return sizeof(int32_t) * 3;
			case CMwStack::ITEM_ID: return sizeof(uint32_t);
#endif
			default: return 0;
			}
		}

		static bool IsDWord(CMwStack::ItemType Type)
		{
			return Type == CMwStack::ITEM_ENUM || Type == CMwStack::ITEM_INT || Type == CMwStack::ITEM_UINT;
		}

		static bool IsPrimitive(CMwStack::ItemType Type)
		{
			return Type == CMwStack::ITEM_BOOL || Type == CMwStack::ITEM_FLOAT || IsDWord(Type);
		}

		static std::string TypeName(const CMwMemberInfoProc::Param& Param, CMwStack::ItemType Type)
		{
			if (Type != CMwStack::ITEM_OBJECT) return ValueTypeName(Type) ? ValueTypeName(Type) : "";

			auto Class = ClassIDToInfo.find(Param.Type.AdditionalInfo);
			return (Class != ClassIDToInfo.end() ? Class->second->GetName() : std::string("CMwNod")) + "@";
		}

		struct Storage
		{
			alignas(16) uint8_t Bytes[64] = {};
			std::string Narrow;
			std::wstring Wide;
		};

		static void ReadArg(asIScriptGeneric* Gen, const ParamBinding& Param, Storage& Value)
		{
			void* Bytes = Value.Bytes;
			if (IsDWord(Param.Type))
			{
				*(uint32_t*)Bytes = Gen->GetArgDWord(Param.ArgIdx);
				return;
			}

			switch (Param.Type)
			{
			case CMwStack::ITEM_BOOL:
				*(uint32_t*)Bytes = Gen->GetArgByte(Param.ArgIdx) ? 1U : 0U;
				break;
			case CMwStack::ITEM_FLOAT:
				*(float*)Bytes = Gen->GetArgFloat(Param.ArgIdx);
				break;
			case CMwStack::ITEM_OBJECT:
				*(void**)Bytes = Gen->GetArgAddress(Param.ArgIdx);
				break;
			case CMwStack::ITEM_STRING:
			{
				Value.Narrow = *(const std::string*)Gen->GetArgAddress(Param.ArgIdx);
				auto String = (CFastString*)Bytes;
				String->Set(Value.Narrow.data(), (uint32_t)Value.Narrow.size());
				break;
			}
#ifdef X64
			case CMwStack::ITEM_WSTRING:
			{
				Value.Wide = *(const std::wstring*)Gen->GetArgAddress(Param.ArgIdx);
				auto String = (CFastStringInt*)Bytes;
				String->CStr = Value.Wide.data();
				String->Count = (uint32_t)Value.Wide.size();
				break;
			}
#endif
			default:
				memcpy(Bytes, Gen->GetArgAddress(Param.ArgIdx), PodSize(Param.Type));
				break;
			}
		}

		static void WriteOut(const ParamBinding& Param, const Storage& Value, void* Target)
		{
			const void* Bytes = Value.Bytes;
			if (IsDWord(Param.Type))
			{
				*(uint32_t*)Target = *(const uint32_t*)Bytes;
				return;
			}

			switch (Param.Type)
			{
			case CMwStack::ITEM_BOOL:
				*(bool*)Target = *(const uint32_t*)Bytes != 0;
				break;
			case CMwStack::ITEM_FLOAT:
				*(float*)Target = *(const float*)Bytes;
				break;
			case CMwStack::ITEM_OBJECT:
				*(void**)Target = *(void* const*)Bytes;
				break;
			case CMwStack::ITEM_STRING:
				*(std::string*)Target = GameStrings::Read(*(const CFastString*)Bytes);
				break;
#ifdef X64
			case CMwStack::ITEM_WSTRING:
				*(std::wstring*)Target = GameStrings::Read(*(const CFastStringInt*)Bytes);
				break;
#endif
			default:
				memcpy(Target, Bytes, PodSize(Param.Type));
				break;
			}
		}

		static void WriteReturn(asIScriptGeneric* Gen, const ParamBinding& Param, const Storage& Value)
		{
			const void* Bytes = Value.Bytes;
			if (IsDWord(Param.Type))
			{
				Gen->SetReturnDWord(*(const uint32_t*)Bytes);
				return;
			}

			switch (Param.Type)
			{
			case CMwStack::ITEM_BOOL:
				Gen->SetReturnByte(*(const uint32_t*)Bytes != 0);
				break;
			case CMwStack::ITEM_FLOAT:
				Gen->SetReturnFloat(*(const float*)Bytes);
				break;
			case CMwStack::ITEM_OBJECT:
				Gen->SetReturnAddress(*(void* const*)Bytes);
				break;
			case CMwStack::ITEM_STRING:
				new (Gen->GetAddressOfReturnLocation()) std::string(GameStrings::Read(*(const CFastString*)Bytes));
				break;
#ifdef X64
			case CMwStack::ITEM_WSTRING:
				new (Gen->GetAddressOfReturnLocation()) std::wstring(GameStrings::Read(*(const CFastStringInt*)Bytes));
				break;
#endif
			default:
				memcpy(Gen->GetAddressOfReturnLocation(), Bytes, PodSize(Param.Type));
				break;
			}
		}

		static void Call(asIScriptGeneric* Gen)
		{
			auto Nod = (CMwNod*)Gen->GetObject();
			auto Bound = (Binding*)Gen->GetAuxiliary();

			std::vector<Storage> Values(Bound->Params.size());
			std::vector<CMwStack::Item> Args;
			Args.reserve(Bound->Params.size());

			for (size_t ParamIdx = 0; ParamIdx < Bound->Params.size(); ParamIdx++)
			{
				const ParamBinding& Param = Bound->Params[ParamIdx];
				if (Param.In) ReadArg(Gen, Param, Values[ParamIdx]);
				Args.push_back(CMwStack::Item{ Values[ParamIdx].Bytes, Param.Type });
			}

			gTwinkie.TrackmaniaMgr.CallProc(Nod, Bound->Proc, Args);

			for (size_t ParamIdx = 0; ParamIdx < Bound->Params.size(); ParamIdx++)
			{
				const ParamBinding& Param = Bound->Params[ParamIdx];
				if (!Param.Out) continue;
				if ((int)ParamIdx == Bound->ReturnIdx) WriteReturn(Gen, Param, Values[ParamIdx]);
				else WriteOut(Param, Values[ParamIdx], Gen->GetArgAddress(Param.ArgIdx));
			}
		}

		static void Register(asIScriptEngine* Engine, CMwClassInfo* Class, CMwMemberInfo* Member, const ClassScope& Scope)
		{
			auto Proc = (CMwMemberInfoProc*)Member;
			auto Bound = std::make_unique<Binding>();
			Bound->Proc = Member;

			std::string ReturnType = "void";
			std::vector<std::string> ArgDecls;

			for (const CMwMemberInfoProc::Param& Param : Proc->GetParams())
			{
				CMwStack::ItemType Type = TwinkTrackmania::GetProcParamItemType(Param.Type);
				std::string Name = TypeName(Param, Type);
				bool In = Param.Flags & CMwMemberInfoProc::PARAM_IN;
				bool Out = !In;
				if (Name.empty() || (In && (Param.Flags & CMwMemberInfoProc::PARAM_OUT))) return;

				ParamBinding Binding{ Type, In, Out, -1 };
				if (Out && Bound->ReturnIdx < 0)
				{
					Bound->ReturnIdx = (int)Bound->Params.size();
					ReturnType = Name;
				}
				else
				{
					Binding.ArgIdx = (int)ArgDecls.size();
					if (Out) ArgDecls.push_back(Name + " &out");
					else if (IsPrimitive(Type) || Type == CMwStack::ITEM_OBJECT) ArgDecls.push_back(Name);
					else ArgDecls.push_back("const " + Name + "&in");
				}
				Bound->Params.push_back(Binding);
			}

			std::string Args;
			for (size_t ArgIdx = 0; ArgIdx < ArgDecls.size(); ArgIdx++) Args += (ArgIdx ? ", " : "") + ArgDecls[ArgIdx];
			std::string Decl = std::format("{} {}({})", ReturnType, Member->GetName(), Args);

			if (!Scope.Type || Scope.HasMethodDecl(Member->GetName(), Decl)) return;

			if (Engine->RegisterObjectMethod(Class->GetName().c_str(), Decl.c_str(), asFUNCTION(Call), asCALL_GENERIC, Bound.get()) >= 0)
			{
				s_Bindings.push_back(std::move(Bound));
			}
		}
	}

	namespace Actions
	{
		static void Invoke(CMwNod* Nod, CMwMemberInfoAction* Member)
		{
			if (Member->Action)
			{
				Member->Action(Nod);
				return;
			}

			CMwStack Stack{};
			gTwinkie.TrackmaniaMgr.PushToStack(&Stack, Member);
			Nod->VirtualParam_Set(&Stack, nullptr);
		}

		static void Call(asIScriptGeneric* Gen)
		{
			auto Nod = (CMwNod*)Gen->GetObject();
			auto Member = (CMwMemberInfoAction*)Gen->GetAuxiliary();
			if (!Nod) return;

			Invoke(Nod, Member);
		}

		static void Register(asIScriptEngine* Engine, CMwClassInfo* Class, CMwMemberInfo* Member, const ClassScope& Scope)
		{
			std::string Decl = std::format("void {}()", Member->GetName());
			if (!Scope.Type || Scope.HasMethodDecl(Member->GetName(), Decl)) return;

			Engine->RegisterObjectMethod(Class->GetName().c_str(), Decl.c_str(), asFUNCTION(Call), asCALL_GENERIC, Member);
		}
	}

	static inline void RegisterClass(asIScriptEngine* Engine, CMwClassInfo* Class)
	{
		if (FindClassType(Engine, Class->GetName())) return;
		ClassIDToInfo[Class->ClassID] = Class;
		ClassNameToInfo[Class->GetName()] = Class;
		int TypeId = Engine->RegisterObjectType(Class->GetName().c_str(), 0, asOBJ_REF | asOBJ_NOCOUNT);
		if (TypeId >= 0) s_TypeCache[Class->GetName()] = Engine->GetTypeInfoById(TypeId);

		if (Class->GetCtorFn()) Engine->RegisterObjectBehaviour(Class->GetName().c_str(), asBEHAVE_FACTORY, (Class->GetName() + std::string("@ f()")).c_str(), asFUNCTION(Class->GetCtorFn()), asCALL_CDECL);
	
//		// TODO: Check if this is how enum registration should be
//#ifdef TMCN
//		if (Class->ClassEnums)
//		{
//			uint32_t EnumID = Class->ClassID;
//			for (size_t EnumIdx = 0; EnumIdx < Class->ClassEnumsCount; EnumIdx++)
//			{
//				CMwEnumInfo* Enum = Class->ClassEnums[EnumIdx];
//
//				Engine->RegisterEnum(Enum->EnumName);
//
//				size_t EnumValueIdx = 0;
//				for (auto& EnumValue : *Enum)
//				{
//					Engine->RegisterEnumValue(Enum->EnumName, EnumValue, (int)EnumValueIdx);
//					EnumValueIdx++;
//				}
//
//				EnumIDToInfo[EnumID] = Enum;
//				EnumNameToInfo[Enum->EnumName] = Enum;
//
//				EnumIdx++;
//				EnumID++;
//			}
//		}
//#endif
	}

	static void RegisterMemberVirtual(asIScriptEngine* Engine, CMwClassInfo* Class, CMwMemberInfo* Member, const ClassScope& Scope)
	{
		using enum CMwMemberInfo::EType;

		RegisterVirtualSetter(Engine, Class, Member, Scope);

		if (Scope.Type && Scope.HasMethod(std::string("get_") + Member->GetName())) return;

		switch (Member->GetType())
		{
		case CLASS:
			Engine->RegisterObjectMethod(
				Class->GetName().c_str(),
				std::format(
					"{}@ get_{}() property",
					((CMwMemberInfoClass*)Member)->GetClassInfo()->GetName(), Member->GetName()
				).c_str(),
				asFUNCTION(VirtualGetAs),
				asCALL_GENERIC,
				Member
			);
			break;
		case STRING:
		case STRINGINT:
			GameStrings::Register(Engine, Class, Member, Scope);
			break;
		default:
		{
			std::string Type = VirtualSetType(Member);
			if (Type.empty()) break;

			Engine->RegisterObjectMethod(
				Class->GetName().c_str(),
				std::format("{} get_{}() property", Type, Member->GetName()).c_str(),
				asFUNCTION(VirtualGetAs),
				asCALL_GENERIC,
				Member
			);
			break;
		}
		}
	}

	static void RegisterMemberNormal(asIScriptEngine* Engine, CMwClassInfo* Class, CMwMemberInfo* Member, const ClassScope& Scope)
	{
		using enum CMwMemberInfo::EType;

#ifdef X86
		if (IsListView(Class, Member))
		{
			ListViews::Register(Engine, Class, Member);
			return;
		}
#endif

		switch (Member->GetType())
		{
		case CLASS:
		{
			Engine->RegisterObjectProperty(
				Class->GetName().c_str(),
				std::format(
					"{}@ {}",
					((CMwMemberInfoClass*)Member)->GetClassInfo()->GetName(), Member->GetName()
				).c_str(),
				Member->MemberOffset
			);
			break;
		}
		case CLASSARRAY:
		{
			Engine->RegisterObjectProperty(
				Class->GetName().c_str(),
				std::format(
					"MwFastArray<{}@> {}",
					((CMwMemberInfoClassArray*)Member)->GetArrayClassInfo()->GetName(), Member->GetName()
				).c_str(),
				Member->MemberOffset
			);
			break;
		}
		case BOOL:
		case INT:
		case NATURAL:
		case REAL:
		// The math types have the same layout as the game's (see Gecko/Exports/Math/Math.h)
		case VEC2:
		case VEC3:
		case VEC4:
		case ISO3:
		case ISO4:
#ifdef X64
		case INT2:
		case INT3:
		case NAT2:
		case NAT3:
#endif
		case COLOR:
		case NATURALRANGE:
		case REALRANGE:
		case BOOLARRAY:
		case COLORARRAY:
		case INTARRAY:
		case NATURALARRAY:
		case REALARRAY:
		case VEC2ARRAY:
		case VEC3ARRAY:
		case VEC4ARRAY:
		case ISO3ARRAY:
		case ISO4ARRAY:
		case BOOLBUFFER:
		case COLORBUFFER:
		case INTBUFFER:
		case NATURALBUFFER:
		case REALBUFFER:
		case VEC2BUFFER:
		case VEC3BUFFER:
		case VEC4BUFFER:
		case ISO3BUFFER:
		case ISO4BUFFER:
		case STRINGARRAY:
		case STRINGBUFFER:
		case STRINGINTARRAY:
		case STRINGINTBUFFER:
#ifdef X64
		case INT2ARRAY:
		case INT3ARRAY:
		case NAT2ARRAY:
		case NAT3ARRAY:
		case INT2BUFFER:
		case INT3BUFFER:
		case NAT2BUFFER:
		case NAT3BUFFER:
#endif
		{
			Engine->RegisterObjectProperty(
				Class->GetName().c_str(),
				std::format(
					"{} {}",
					g_MemberTypeSignatures[Member->GetType()], 
					Member->GetName()
				).c_str(),
				Member->MemberOffset
			);
			break;
		}
		case INTRANGE:
		{
			Engine->RegisterObjectProperty(Class->GetName().c_str(), std::format("int {}", Member->GetName()).c_str(), Member->MemberOffset);
			break;
		}
		case ID:
		{
			Engine->RegisterObjectProperty(Class->GetName().c_str(), std::format("MwId {}", Member->GetName()).c_str(), Member->MemberOffset);
			break;
		}
#ifdef X64
		case DATAREF:
		{
			Engine->RegisterObjectProperty(Class->GetName().c_str(), std::format("DataRef {}", Member->GetName()).c_str(), Member->MemberOffset);
			break;
		}
		case RGBACOLOR:
		{
			Engine->RegisterObjectProperty(Class->GetName().c_str(), std::format("RGBAColor {}", Member->GetName()).c_str(), Member->MemberOffset);
			break;
		}
#endif
		case CLASSBUFFER:
		{
			Engine->RegisterObjectProperty(
				Class->GetName().c_str(),
				std::format(
					"MwFastBuffer<{}@> {}",
					((CMwMemberInfoClassArray*)Member)->GetArrayClassInfo()->GetName(), Member->GetName()
				).c_str(),
				Member->MemberOffset
			);
			break;
		}
#ifdef X64
		case CLASSSARRAY:
		case CLASSSTRIDEDARRAY:
		case CLASSBUFFERCAT:
		{
			const char* Container = Member->GetType() == CLASSSARRAY ? "MwSArray" : Member->GetType() == CLASSSTRIDEDARRAY ? "MwStridedArray" : "MwFastBufferCat";
			Engine->RegisterObjectProperty(
				Class->GetName().c_str(),
				std::format(
					"{}<{}@> {}",
					Container, ((CMwMemberInfoClassArray*)Member)->GetArrayClassInfo()->GetName(), Member->GetName()
				).c_str(),
				Member->MemberOffset
			);
			break;
		}
		case BOOLSARRAY:
		case BOOLSTRIDEDARRAY:
		case BOOLBUFFERCAT:
		case INTSARRAY:
		case INTSTRIDEDARRAY:
		case INTBUFFERCAT:
		case NATURALSARRAY:
		case NATURALSTRIDEDARRAY:
		case NATURALBUFFERCAT:
		case REALSARRAY:
		case REALSTRIDEDARRAY:
		case REALBUFFERCAT:
		case VEC2SARRAY:
		case VEC2STRIDEDARRAY:
		case VEC2BUFFERCAT:
		case VEC3SARRAY:
		case VEC3STRIDEDARRAY:
		case VEC3BUFFERCAT:
		case VEC4SARRAY:
		case VEC4STRIDEDARRAY:
		case VEC4BUFFERCAT:
		case ISO3SARRAY:
		case ISO3STRIDEDARRAY:
		case ISO3BUFFERCAT:
		case ISO4SARRAY:
		case ISO4STRIDEDARRAY:
		case ISO4BUFFERCAT:
		{
			Engine->RegisterObjectProperty(
				Class->GetName().c_str(),
				std::format("{} {}", g_MemberTypeSignatures[Member->GetType()], Member->GetName()).c_str(),
				Member->MemberOffset
			);
			break;
		}
#endif
		case STRING:
		case STRINGINT:
		{
			GameStrings::Register(Engine, Class, Member, Scope);
			break;
		}
		default:
		{
			break;
		}
		}
	}

	// Registers all classes available from the engine manager.
	void RegistrarFromTm(asIScriptEngine* Engine)
	{
		CMwEngineManager* EngineMgr = gTwinkie.TrackmaniaMgr.GetEngineManager();
		s_TypeCache.clear();

		for (auto& TmEngine : EngineMgr->Engines)
		{
			if (!TmEngine) continue;

#ifdef X86
			for (uint32_t ClassIdx = 0; ClassIdx < TmEngine->ClassesAmount; ClassIdx++)
#else
			for (auto& Class : TmEngine->Classes)
#endif
			{
#ifdef X86
				auto Class = TmEngine->Classes[ClassIdx];
#endif
				if (!Class) continue;

				RegisterClass(Engine, Class);
			}
		}
		for (auto& TmEngine : EngineMgr->Engines)
		{
			if (!TmEngine) continue;

#ifdef X86
			for (uint32_t ClassIdx = 0; ClassIdx < TmEngine->ClassesAmount; ClassIdx++)
#else
			for (auto& Class : TmEngine->Classes)
#endif
			{
#ifdef X86
				auto Class = TmEngine->Classes[ClassIdx];
#endif
				if (!Class) continue;

				ClassScope Scope(FindClassType(Engine, Class->GetName()));
				CMwClassInfo* Parent = Class;
				while (Parent)
				{
					for (uint32_t MemberIdx = 0; MemberIdx < Parent->GetMembersAmount(); MemberIdx++)
					{
						CMwMemberInfo* Member = Parent->GetMembers()[MemberIdx];
						std::string MemberName = Member->GetName();
						bool IsCallable = Member->GetType() == CMwMemberInfo::PROC || Member->GetType() == CMwMemberInfo::ACTION;

						if (Scope.Type && (Scope.HasProperty(MemberName) || Scope.HasMethod("get_" + MemberName) || Scope.HasMethod("set_" + MemberName) || (!IsCallable && Scope.HasMethod(MemberName))))
							continue;

						if (Member->GetType() == CMwMemberInfo::PROC)
							Procs::Register(Engine, Class, Member, Scope);
						else if (Member->GetType() == CMwMemberInfo::ACTION)
							Actions::Register(Engine, Class, Member, Scope);
						// Non-virtual
						// TODO: Use Member->MemberFlags0/1 to know if to use VirtualGet/Set.
						else if (Member->MemberOffset <= 32767 && !TwinkTrackmania::IsVirtualGet(Member))
							RegisterMemberNormal(Engine, Class, Member, Scope);
						else
							RegisterMemberVirtual(Engine, Class, Member, Scope);

						Scope.Sync();
					}
					Parent = Parent->ParentClassInfo;
				}
			}
		}
		for (auto& TmEngine : EngineMgr->Engines)
		{
			if (!TmEngine) continue;

#ifdef X86
			for (uint32_t ClassIdx = 0; ClassIdx < TmEngine->ClassesAmount; ClassIdx++)
#else
			for (auto& Class : TmEngine->Classes)
#endif
			{
#ifdef X86
				auto Class = TmEngine->Classes[ClassIdx];
#endif
				if (!Class) continue;

				CMwClassInfo* Parent = Class->ParentClassInfo;
				bool HasMwNodParent = false;
				while (Parent)
				{
					Engine->RegisterObjectMethod(
						Parent->GetName().c_str(),
						std::format(
							"{}@ opCast()",
							Class->GetName()
						).c_str(),
						asFUNCTION(Caster),
						asCALL_GENERIC,
						Class
					);

					Engine->RegisterObjectMethod(
						Class->GetName().c_str(),
						std::format(
							"{}@ opCast()",
							Parent->GetName()
						).c_str(),
						asFUNCTION(Caster),
						asCALL_GENERIC,
						Parent
					);

					if (Parent->GetName() == "CMwNod")
						HasMwNodParent = true;

					Parent = Parent->ParentClassInfo;
				}
				asITypeInfo* ClassType = HasMwNodParent ? FindClassType(Engine, Class->GetName()) : nullptr;
				if (ClassType && !ClassType->GetMethodByDecl("CMwNod@ opImplCast()"))
				{
					Engine->RegisterObjectMethod(
						Class->GetName().c_str(),
						"CMwNod@ opImplCast()",
						asFUNCTION(Caster),
						asCALL_GENERIC,
						Class->ParentClassInfo
					);
				}
			}
#ifdef _DEBUG
			std::cout << "Registered engine " << TmEngine->EngineName << " (ID 0x" << std::hex << TmEngine->EngineID << std::dec << ")\n";
#endif
		}
		s_TypeCache.clear();
	}

	void Registrar(asIScriptEngine* Engine)
	{
		BaseTypes::RegistrarBaseTypes(Engine);
		MwIds::Register(Engine);
		RgbaColors::Register(Engine);
		DataRefs::Register(Engine);

		ConstStrings::Register(Engine);

		AllowStringSubtypes = true;
		GameStrings::RegisterArrays<CFastString>(Engine);
		if (!IsGame(EGame::Trackmania1)) GameStrings::RegisterArrays<CFastStringInt>(Engine);
		AllowStringSubtypes = false;

		RegistrarFromTm(Engine);

		RegisterAll(Engine, s_Exports);
	}

	void Cleanup()
	{
		Procs::s_Bindings.clear();
	}
}

namespace TwinkieX
{
	namespace GT = Gecko::Exports::Trackmania;

	CMwNod* GetApp() { return GT::GetApp(); }
	CMwNod* GetCmdBufferCore() { return GT::GetCmdBufferCore(); }
	CMwNod* GetSystemConfig() { return GT::GetSystemConfig(); }

	CMwNod* GetFidFromNod(CMwNod* Nod)
	{
		return Nod and TwinkTrackmania::IsNodKindOf(Nod, "CMwNod") ? gTwinkie.TrackmaniaMgr.GetNodFid(Nod) : nullptr;
	}
}

namespace TwinkieX::Trackmania
{
	static_assert(sizeof(MwId) == sizeof(uint32_t));
	static_assert(sizeof(RGBAColor) == sizeof(GT::RgbaColors::RGBAColor));

	std::string MwId::GetName() const { return GT::MwIds::GetName(&Value); }
	void MwId::SetName(const std::string& Name) { GT::MwIds::SetName(Name, &Value); }
	bool MwId::IsValid() const { return GT::MwIds::IsValid(&Value); }

	RGBAColor::RGBAColor(const vec3& Color) : r(GT::RgbaColors::ToChannel(Color[0])), g(GT::RgbaColors::ToChannel(Color[1])), b(GT::RgbaColors::ToChannel(Color[2])), a(255) {}
	RGBAColor::RGBAColor(const vec4& Color) : r(GT::RgbaColors::ToChannel(Color[0])), g(GT::RgbaColors::ToChannel(Color[1])), b(GT::RgbaColors::ToChannel(Color[2])), a(GT::RgbaColors::ToChannel(Color[3])) {}

	uint32_t RGBAColor::GetRgba() const
	{
		uint32_t Rgba = 0;
		std::memcpy(&Rgba, this, sizeof(Rgba));
		return Rgba;
	}

	void RGBAColor::SetRgba(uint32_t Rgba)
	{
		std::memcpy(this, &Rgba, sizeof(Rgba));
	}

	vec3 RGBAColor::ToVec3() const
	{
		auto Color = GT::RgbaColors::ToVec3((const GT::RgbaColors::RGBAColor*)this);
		return {{ Color.x, Color.y, Color.z }};
	}

	vec4 RGBAColor::ToVec4() const
	{
		auto Color = GT::RgbaColors::ToVec4((const GT::RgbaColors::RGBAColor*)this);
		return {{ Color.x, Color.y, Color.z, Color.w }};
	}

	std::wstring GetDataRefFilename(void* DataRef)
	{
		return DataRef ? GT::DataRefs::GetFilename(DataRef) : std::wstring();
	}

	void SetDataRefFilename(void* DataRef, const std::wstring& Filename)
	{
		if (DataRef) GT::DataRefs::SetFilename(Filename, DataRef);
	}

	CMwClassInfo* GetClassInfo(const std::string& ClassName)
	{
		auto It = GT::ClassNameToInfo.find(ClassName);
		return It != GT::ClassNameToInfo.end() ? It->second : nullptr;
	}

	CMwClassInfo* GetClassInfo(uint32_t ClassId)
	{
		auto It = GT::ClassIDToInfo.find(ClassId);
		return It != GT::ClassIDToInfo.end() ? It->second : nullptr;
	}

	CMwMemberInfo* FindMember(CMwNod* Nod, const std::string& MemberName)
	{
		return Nod ? GT::FindNodMember(Nod, MemberName) : nullptr;
	}

	bool IsKindOf(CMwNod* Nod, const std::string& ClassName)
	{
		return Nod and TwinkTrackmania::IsNodKindOf(Nod, ClassName);
	}

	CMwNod* Cast(CMwNod* Nod, const std::string& ClassName)
	{
		CMwClassInfo* To = GetClassInfo(ClassName);
		return To and IsKindOf(Nod, "CMwNod") ? GT::CastNod(Nod, To) : nullptr;
	}

	static bool IsPlainMember(const CMwMemberInfo* Member)
	{
		return Member->MemberOffset <= 32767U and not TwinkTrackmania::IsVirtualGet(Member);
	}

	static void* MemberAddress(CMwNod* Nod, const CMwMemberInfo* Member)
	{
		return (void*)((uintptr_t)Nod + Member->MemberOffset);
	}

	static bool WriteNod(CMwNod* Nod, CMwMemberInfo* Member, CMwNod* Value)
	{
		if (not IsPlainMember(Member)) return GT::WriteVirtualValue(Nod, Member, Value);
		*(CMwNod**)MemberAddress(Nod, Member) = Value;
		return true;
	}

	CMwNod* GetNod(CMwNod* Nod, const std::string& MemberName)
	{
		CMwMemberInfo* Member = FindMember(Nod, MemberName);
		if (not Member or Member->GetType() != CMwMemberInfo::CLASS) return nullptr;
		return gTwinkie.TrackmaniaMgr.ParamGet<CMwNod*>(Nod, Member);
	}

	bool SetNod(CMwNod* Nod, const std::string& MemberName, CMwNod* Value)
	{
		CMwMemberInfo* Member = FindMember(Nod, MemberName);
		if (not Member or Member->GetType() != CMwMemberInfo::CLASS) return false;
		return WriteNod(Nod, Member, Value);
	}

	bool GetValue(CMwNod* Nod, const std::string& MemberName, void* Out, size_t Size)
	{
		CMwMemberInfo* Member = Out ? FindMember(Nod, MemberName) : nullptr;
		if (not Member) return false;

		if (Member->GetType() == CMwMemberInfo::CLASS)
		{
			CMwNod* Child = gTwinkie.TrackmaniaMgr.ParamGet<CMwNod*>(Nod, Member);
			std::memcpy(Out, &Child, (std::min)(Size, sizeof(Child)));
			return true;
		}

		if (IsPlainMember(Member))
		{
			std::memcpy(Out, MemberAddress(Nod, Member), Size);
			return true;
		}

		alignas(16) uint8_t Value[64] = {};
		size_t ValueSize = GT::ReadVirtualValue(Nod, Member, Value);
		if (not ValueSize) return false;
		std::memcpy(Out, Value, (std::min)(Size, ValueSize));
		return true;
	}

	bool GetList(CMwNod* Nod, const std::string& MemberName, ListView& List)
	{
		return GT::ReadList(Nod, FindMember(Nod, MemberName), List);
	}

	bool SetValue(CMwNod* Nod, const std::string& MemberName, const void* Value, size_t Size)
	{
		CMwMemberInfo* Member = Value ? FindMember(Nod, MemberName) : nullptr;
		if (not Member) return false;

		if (Member->GetType() == CMwMemberInfo::CLASS)
		{
			if (Size != sizeof(CMwNod*)) return false;
			return WriteNod(Nod, Member, *(CMwNod* const*)Value);
		}

		if (IsPlainMember(Member))
		{
			std::memcpy(MemberAddress(Nod, Member), Value, Size);
			return true;
		}

		if (not GT::VirtualValueSize(Member)) return false;
		alignas(16) uint8_t Buffer[64] = {};
		std::memcpy(Buffer, Value, (std::min)(Size, sizeof(Buffer)));
		return GT::WriteVirtualValue(Nod, Member, Buffer);
	}

	bool GetBool(CMwNod* Nod, const std::string& MemberName)
	{
		CMwMemberInfo* Member = FindMember(Nod, MemberName);
		if (not Member or Member->GetType() != CMwMemberInfo::BOOL) return false;
		if (IsPlainMember(Member)) return *(const bool*)MemberAddress(Nod, Member);

		alignas(16) uint8_t Value[64] = {};
		GT::ReadVirtualValue(Nod, Member, Value);
		return *(const uint32_t*)Value != 0;
	}

	bool SetBool(CMwNod* Nod, const std::string& MemberName, bool Value)
	{
		CMwMemberInfo* Member = FindMember(Nod, MemberName);
		if (not Member or Member->GetType() != CMwMemberInfo::BOOL) return false;
		if (IsPlainMember(Member))
		{
			*(bool*)MemberAddress(Nod, Member) = Value;
			return true;
		}

		uint32_t Bool = Value ? 1U : 0U;
		return GT::WriteVirtualValue(Nod, Member, &Bool);
	}

	std::string GetString(CMwNod* Nod, const std::string& MemberName)
	{
		CMwMemberInfo* Member = FindMember(Nod, MemberName);
		if (not Member) return {};
		if (Member->GetType() == CMwMemberInfo::STRING) return GT::GameStrings::Get<CFastString>(Nod, Member);
		if (Member->GetType() == CMwMemberInfo::STRINGINT) return GT::ToUtf8(GT::GameStrings::Get<CFastStringInt>(Nod, Member));
		return {};
	}

	bool SetString(CMwNod* Nod, const std::string& MemberName, const std::string& Value)
	{
		CMwMemberInfo* Member = FindMember(Nod, MemberName);
		if (not Member) return false;
		if (Member->GetType() == CMwMemberInfo::STRING) return GT::GameStrings::Set<CFastString>(Nod, Member, Value);
		if (Member->GetType() == CMwMemberInfo::STRINGINT) return GT::GameStrings::Set<CFastStringInt>(Nod, Member, GT::FromUtf8(Value));
		return false;
	}

	std::wstring GetWString(CMwNod* Nod, const std::string& MemberName)
	{
		CMwMemberInfo* Member = FindMember(Nod, MemberName);
		if (not Member) return {};
		if (Member->GetType() == CMwMemberInfo::STRINGINT) return GT::GameStrings::Get<CFastStringInt>(Nod, Member);
		if (Member->GetType() == CMwMemberInfo::STRING) return GT::FromUtf8(GT::GameStrings::Get<CFastString>(Nod, Member));
		return {};
	}

	bool SetWString(CMwNod* Nod, const std::string& MemberName, const std::wstring& Value)
	{
		CMwMemberInfo* Member = FindMember(Nod, MemberName);
		if (not Member) return false;
		if (Member->GetType() == CMwMemberInfo::STRINGINT) return GT::GameStrings::Set<CFastStringInt>(Nod, Member, Value);
		if (Member->GetType() == CMwMemberInfo::STRING) return GT::GameStrings::Set<CFastString>(Nod, Member, GT::ToUtf8(Value));
		return false;
	}

	bool CallAction(CMwNod* Nod, const std::string& ActionName)
	{
		CMwMemberInfo* Member = FindMember(Nod, ActionName);
		if (not Member or Member->GetType() != CMwMemberInfo::ACTION) return false;
		GT::Actions::Invoke(Nod, (CMwMemberInfoAction*)Member);
		return true;
	}

	bool BufferAdd(CFastBufferGen* Buffer, const void* Value, uint32_t ElemSize, EBufferElement Element)
	{
		if (not Buffer or not Value or not ElemSize) return false;
		if (not GT::BaseTypes::CFastBuffer_Reserve(Buffer, Buffer->Size + 1, ElemSize, Element, Value)) return false;
		std::memcpy(Buffer->Get(Buffer->Size, ElemSize), Value, ElemSize);
		Buffer->Size++;
		return true;
	}

	bool BufferRemoveRange(CFastBufferGen* Buffer, uint32_t Index, uint32_t Count, uint32_t ElemSize)
	{
		if (not Buffer or not Buffer->Ptr or (uint64_t)Index + Count > Buffer->Size) return false;
		if (Count and GT::BaseTypes::CFastBuffer_IsMistyped(Buffer, ElemSize)) return false;
		GT::BaseTypes::ShiftOut(Buffer, Index, Count, ElemSize);
		return true;
	}

	bool BufferRemove(CFastBufferGen* Buffer, uint32_t Index, uint32_t ElemSize)
	{
		return BufferRemoveRange(Buffer, Index, 1, ElemSize);
	}

	std::string ReadString(const CFastString& Str) { return GT::ReadGameString(Str); }
	std::wstring ReadString(const CFastStringInt& Str) { return GT::ReadGameWString(Str); }
	bool AssignString(CFastString* Str, const std::string& Value) { return Str and GT::AssignGameString(Str, Value); }
	bool AssignString(CFastStringInt* Str, const std::wstring& Value) { return Str and GT::AssignGameWString(Str, Value); }
	std::string ToUtf8(const std::wstring& Str) { return GT::ToUtf8(Str); }
	std::wstring FromUtf8(const std::string& Str) { return GT::FromUtf8(Str); }
}