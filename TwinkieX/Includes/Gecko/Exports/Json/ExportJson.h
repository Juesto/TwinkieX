#pragma once
#include <Gecko/ScriptManager.h>
#include <Gecko/LiveCount.h>

namespace Gecko::Exports::Json
{
	enum class Type : int { Unknown = 0, String = 1, Number = 2, Object = 3, Array = 4, Boolean = 5, Null = 6 };

	class Value : public LiveCount<Value>
	{
		mutable int RefCount = 1;

	public:
		Type Kind = Type::Null;
		std::string Text;
		double Number = 0.0;
		bool Boolean = false;
		std::vector<Value*> Items;
		std::vector<std::pair<std::string, Value*>> Members;

		Value() = default;
		explicit Value(Type Kind) : Kind(Kind) {}
		~Value();
		Value(const Value&) = delete;
		Value& operator=(const Value&) = delete;

		void AddRef() const;
		void Release() const;

		void Clear();
		void CopyFrom(const Value& Other);
		Value* Find(std::string_view Key) const;
	};

	Value* Parse(std::string_view Source, std::string& Error);
	std::string Write(const Value* Root, bool Pretty);
	Value* FromScript(void* Ref, int TypeId);

	void RegisterTypes(asIScriptEngine* Engine);
	void RegisterArrayToJson(asIScriptEngine* Engine);
	void RegisterDictionaryToJson(asIScriptEngine* Engine);
	void Registrar(asIScriptEngine* Engine);
}
