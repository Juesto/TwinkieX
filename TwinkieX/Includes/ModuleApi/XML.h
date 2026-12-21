#pragma once
#include <Utils/Offsets.h>
#include <string>

namespace TwinkieX::XML
{
	class Node
	{
	public:
		TWINKIEX_API Node();
		TWINKIEX_API Node(const Node& Other);
		TWINKIEX_API Node& operator=(const Node& Other);
		TWINKIEX_API ~Node();

		explicit operator bool() const { return Ptr != nullptr and Doc != nullptr; }

		TWINKIEX_API std::string Name() const;
		TWINKIEX_API Node FirstChild() const;
		TWINKIEX_API Node LastChild() const;
		TWINKIEX_API Node Child(const std::string& Name) const;
		TWINKIEX_API Node NextSibling() const;
		TWINKIEX_API std::string Attribute(const std::string& Name, const std::string& Default = "") const;
		TWINKIEX_API std::string Content() const;

	private:
		friend class Document;
		Node(void* NodePtr, void* DocPtr);
		void* Ptr;
		void* Doc;
	};

	class Document
	{
	public:
		TWINKIEX_API Document();
		Document(const Document&) = delete;
		Document& operator=(const Document&) = delete;
		TWINKIEX_API ~Document();

		TWINKIEX_API bool LoadString(const std::string& Xml);
		TWINKIEX_API Node Root();

	private:
		void* Impl;
	};
}
