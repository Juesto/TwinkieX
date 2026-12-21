#include "pch.h"
#include "Xml.h"
#include <ModuleApi/XML.h>
#include <deque>

namespace Gecko::Exports::Xml
{
	enum class NodeKind
	{
		Document,
		Element,
		PCData,
		CData,
	};

	struct XmlNode
	{
		NodeKind Kind = NodeKind::Element;
		std::string Name;
		std::string Value;
		std::vector<std::pair<std::string, std::string>> Attributes;
		XmlNode* Parent = nullptr;
		XmlNode* FirstChild = nullptr;
		XmlNode* LastChild = nullptr;
		XmlNode* NextSibling = nullptr;
	};

	class Document
	{
		int RefCount = 1;

	public:
		std::vector<std::unique_ptr<std::deque<XmlNode>>> Trees;
		XmlNode* RootNode = nullptr;

		Document() { Reset(); }

		void AddRef() { RefCount++; }
		void Release() { if (!--RefCount) delete this; }

		void Reset()
		{
			Trees.push_back(std::make_unique<std::deque<XmlNode>>());
			RootNode = NewNode(NodeKind::Document, nullptr);
		}

		XmlNode* NewNode(NodeKind Kind, XmlNode* Parent)
		{
			XmlNode& Node = Trees.back()->emplace_back();
			Node.Kind = Kind;
			Node.Parent = Parent;
			if (Parent)
			{
				if (Parent->LastChild) Parent->LastChild->NextSibling = &Node;
				else Parent->FirstChild = &Node;
				Parent->LastChild = &Node;
			}
			return &Node;
		}

		bool Load(std::string_view Text);
	};

	class Parser
	{
		std::string_view Src;
		size_t Pos = 0;
		Document* Doc;

		bool AtEnd() const { return Pos >= Src.size(); }
		char Peek(size_t Offset = 0) const { return Pos + Offset < Src.size() ? Src[Pos + Offset] : '\0'; }
		bool StartsWith(std::string_view Text) const { return Src.substr(Pos, Text.size()) == Text; }

		static bool IsSpace(char C) { return C == ' ' or C == '\t' or C == '\n' or C == '\r'; }
		static bool IsNameStart(char C)
		{
			auto U = (unsigned char)C;
			return (U >= 'a' and U <= 'z') or (U >= 'A' and U <= 'Z') or U == '_' or U == ':' or U >= 0x80;
		}
		static bool IsNameChar(char C)
		{
			return IsNameStart(C) or (C >= '0' and C <= '9') or C == '-' or C == '.';
		}

		void SkipSpace()
		{
			while (!AtEnd() and IsSpace(Src[Pos])) Pos++;
		}

		std::string ReadName()
		{
			size_t Start = Pos;
			while (!AtEnd() and IsNameChar(Src[Pos])) Pos++;
			return std::string(Src.substr(Start, Pos - Start));
		}

		static void AppendUtf8(std::string& Out, uint32_t Code)
		{
			if (Code < 0x80) Out += (char)Code;
			else if (Code < 0x800)
			{
				Out += (char)(0xC0 | (Code >> 6));
				Out += (char)(0x80 | (Code & 0x3F));
			}
			else if (Code < 0x10000)
			{
				Out += (char)(0xE0 | (Code >> 12));
				Out += (char)(0x80 | ((Code >> 6) & 0x3F));
				Out += (char)(0x80 | (Code & 0x3F));
			}
			else
			{
				Out += (char)(0xF0 | ((Code >> 18) & 0x07));
				Out += (char)(0x80 | ((Code >> 12) & 0x3F));
				Out += (char)(0x80 | ((Code >> 6) & 0x3F));
				Out += (char)(0x80 | (Code & 0x3F));
			}
		}

		static size_t DecodeEntity(std::string_view In, std::string& Out)
		{
			if (In.size() < 2) return 0;
			if (In[1] == '#')
			{
				bool Hex = In.size() > 2 and In[2] == 'x';
				size_t Idx = Hex ? 3 : 2;
				size_t DigitsStart = Idx;
				uint32_t Code = 0;
				for (; Idx < In.size(); Idx++)
				{
					char C = In[Idx];
					if (C >= '0' and C <= '9') Code = Code * (Hex ? 16 : 10) + (uint32_t)(C - '0');
					else if (Hex and C >= 'a' and C <= 'f') Code = Code * 16 + (uint32_t)(C - 'a' + 10);
					else if (Hex and C >= 'A' and C <= 'F') Code = Code * 16 + (uint32_t)(C - 'A' + 10);
					else break;
				}
				if (Idx == DigitsStart or Idx >= In.size() or In[Idx] != ';') return 0;
				AppendUtf8(Out, Code);
				return Idx + 1;
			}

			static constexpr std::pair<std::string_view, char> Named[] = { { "&amp;", '&' }, { "&apos;", '\'' }, { "&gt;", '>' }, { "&lt;", '<' }, { "&quot;", '"' } };
			for (const auto& [Entity, Char] : Named)
			{
				if (In.substr(0, Entity.size()) != Entity) continue;
				Out += Char;
				return Entity.size();
			}
			return 0;
		}

		static std::string Decode(std::string_view In, bool Attribute, bool Escapes)
		{
			std::string Out;
			Out.reserve(In.size());
			for (size_t Idx = 0; Idx < In.size(); Idx++)
			{
				char C = In[Idx];
				if (C == '\r')
				{
					Out += Attribute ? ' ' : '\n';
					if (Idx + 1 < In.size() and In[Idx + 1] == '\n') Idx++;
					continue;
				}
				if (Attribute and (C == '\n' or C == '\t'))
				{
					Out += ' ';
					continue;
				}
				if (Escapes and C == '&')
				{
					size_t Used = DecodeEntity(In.substr(Idx), Out);
					if (Used)
					{
						Idx += Used - 1;
						continue;
					}
				}
				Out += C;
			}
			return Out;
		}

		bool SkipDoctype()
		{
			int Depth = 0;
			while (!AtEnd())
			{
				char C = Src[Pos];
				if (C == '"' or C == '\'')
				{
					size_t End = Src.find(C, Pos + 1);
					if (End == std::string_view::npos) return false;
					Pos = End + 1;
					continue;
				}
				if (StartsWith("<!--"))
				{
					size_t End = Src.find("-->", Pos + 4);
					if (End == std::string_view::npos) return false;
					Pos = End + 3;
					continue;
				}
				Pos++;
				if (C == '[' or C == '<') Depth++;
				else if (C == ']') Depth--;
				else if (C == '>')
				{
					if (Depth == 0) return true;
					Depth--;
				}
			}
			return false;
		}

		bool ParseElement(XmlNode*& Cursor)
		{
			Pos++;
			XmlNode* Element = Doc->NewNode(NodeKind::Element, Cursor);
			Element->Name = ReadName();

			while (true)
			{
				bool HadSpace = IsSpace(Peek());
				SkipSpace();
				if (AtEnd()) return false;

				char C = Src[Pos];
				if (C == '/')
				{
					if (Peek(1) != '>') return false;
					Pos += 2;
					return true;
				}
				if (C == '>')
				{
					Pos++;
					Cursor = Element;
					return true;
				}
				if (!HadSpace or !IsNameStart(C)) return false;

				std::string Name = ReadName();
				SkipSpace();
				if (Peek() != '=') return false;
				Pos++;
				SkipSpace();

				char Quote = Peek();
				if (Quote != '"' and Quote != '\'') return false;
				size_t End = Src.find(Quote, Pos + 1);
				if (End == std::string_view::npos) return false;

				Element->Attributes.emplace_back(std::move(Name), Decode(Src.substr(Pos + 1, End - Pos - 1), true, true));
				Pos = End + 1;
			}
		}

		bool ParseEndTag(XmlNode*& Cursor)
		{
			Pos += 2;
			std::string Name = ReadName();
			if (Cursor->Kind != NodeKind::Element or Name != Cursor->Name) return false;
			SkipSpace();
			if (Peek() != '>') return false;
			Pos++;
			Cursor = Cursor->Parent;
			return true;
		}

	public:
		Parser(std::string_view Src_, Document* Doc_) : Src(Src_), Doc(Doc_) {}

		bool Parse()
		{
			if (StartsWith("\xEF\xBB\xBF")) Pos += 3;

			XmlNode* Cursor = Doc->RootNode;
			while (!AtEnd())
			{
				if (Src[Pos] == '<')
				{
					if (StartsWith("<!--"))
					{
						size_t End = Src.find("-->", Pos + 4);
						if (End == std::string_view::npos) return false;
						Pos = End + 3;
					}
					else if (StartsWith("<![CDATA["))
					{
						size_t End = Src.find("]]>", Pos + 9);
						if (End == std::string_view::npos) return false;
						XmlNode* Node = Doc->NewNode(NodeKind::CData, Cursor);
						Node->Value = Decode(Src.substr(Pos + 9, End - Pos - 9), false, false);
						Pos = End + 3;
					}
					else if (StartsWith("<!DOCTYPE"))
					{
						Pos += 9;
						if (!SkipDoctype()) return false;
					}
					else if (StartsWith("<?"))
					{
						if (!IsNameStart(Peek(2))) return false;
						size_t End = Src.find("?>", Pos + 2);
						if (End == std::string_view::npos) return false;
						Pos = End + 2;
					}
					else if (StartsWith("</"))
					{
						if (!ParseEndTag(Cursor)) return false;
					}
					else if (IsNameStart(Peek(1)))
					{
						if (!ParseElement(Cursor)) return false;
					}
					else
					{
						return false;
					}
					continue;
				}

				size_t Start = Pos;
				size_t End = Src.find('<', Pos);
				if (End == std::string_view::npos) End = Src.size();
				Pos = End;

				std::string_view Text = Src.substr(Start, End - Start);
				if (Text.find_first_not_of(" \t\r\n") == std::string_view::npos) continue;
				if (!Cursor->Parent) continue;

				XmlNode* Node = Doc->NewNode(NodeKind::PCData, Cursor);
				Node->Value = Decode(Text, false, true);
			}

			if (Cursor != Doc->RootNode) return false;
			for (XmlNode* Child = Doc->RootNode->FirstChild; Child; Child = Child->NextSibling)
				if (Child->Kind == NodeKind::Element) return true;
			return false;
		}
	};

	bool Document::Load(std::string_view Text)
	{
		Reset();
		size_t Terminator = Text.find('\0');
		if (Terminator != std::string_view::npos) Text = Text.substr(0, Terminator);
		return Parser(Text, this).Parse();
	}

	struct Node
	{
		XmlNode* Ptr = nullptr;
		Document* Doc = nullptr;

		Node() = default;
		Node(XmlNode* Ptr_, Document* Doc_) : Ptr(Ptr_), Doc(Doc_) { if (Doc) Doc->AddRef(); }
		Node(const Node& Other) : Ptr(Other.Ptr), Doc(Other.Doc) { if (Doc) Doc->AddRef(); }
		~Node() { if (Doc) Doc->Release(); }

		Node& operator=(const Node& Other)
		{
			if (Other.Doc) Other.Doc->AddRef();
			if (Doc) Doc->Release();
			Ptr = Other.Ptr;
			Doc = Other.Doc;
			return *this;
		}

		Node Related(XmlNode* Target) const { return Target ? Node(Target, Doc) : Node(); }
	};

	static void ParseError()
	{
		if (asIScriptContext* Ctx = asGetActiveContext()) Ctx->SetException("Failed to parse XML string!");
	}

	/*
	!CompatMeta
	for     XML
	with    XML::Document@ Document()
	with    XML::Document@ Document(const string&in xml)
	with    void $beh5()
	with    void $beh6()
	being   behavior
	of      Document
	declare full
	since   v1.0.0
	!CompatMeta
	*/
	static Document* Document_Factory()
	{
		return new Document();
	}

	static Document* Document_FactoryXml(const std::string& Text)
	{
		auto Doc = new Document();
		if (Doc->Load(Text)) return Doc;
		ParseError();
		Doc->Release();
		return nullptr;
	}

	/*
	!CompatMeta
	for     XML
	with    void LoadString(const string&in xml)
	with    XML::Node Root()
	being   method
	of      Document
	declare full
	since   v1.0.0
	!CompatMeta
	*/
	static void Document_LoadString(const std::string& Text, Document* Self)
	{
		if (!Self->Load(Text)) ParseError();
	}

	static Node Document_Root(Document* Self)
	{
		return Node(Self->RootNode, Self);
	}

	/*
	!CompatMeta
	for     XML
	with    Node()
	with    Node(const XML::Node&in)
	with    ~Node()
	being   behavior
	of      Node
	declare full
	since   v1.0.0
	!CompatMeta
	*/
	static void Node_Construct(Node* Self) { new (Self) Node(); }
	static void Node_ConstructCopy(const Node& Other, Node* Self) { new (Self) Node(Other); }
	static void Node_Destruct(Node* Self) { Self->~Node(); }

	/*
	!CompatMeta
	for     XML
	with    XML::Node& opAssign(const XML::Node&in)
	with    bool opImplConv() const
	with    string Name() const
	with    XML::Node FirstChild() const
	with    XML::Node LastChild() const
	with    XML::Node Child(const string&in name) const
	with    XML::Node NextSibling() const
	with    string Attribute(const string&in name, const string&in def = "") const
	with    string Content() const
	being   method
	of      Node
	declare full
	since   v1.0.0
	!CompatMeta
	*/
	static Node& Node_Assign(const Node& Other, Node* Self) { return *Self = Other; }
	static bool Node_ImplConv(const Node* Self) { return Self->Ptr and Self->Doc; }

	static std::string Node_Name(const Node* Self)
	{
		return Self->Ptr and Self->Ptr->Kind == NodeKind::Element ? Self->Ptr->Name : std::string();
	}

	static Node Node_FirstChild(const Node* Self) { return Self->Related(Self->Ptr ? Self->Ptr->FirstChild : nullptr); }
	static Node Node_LastChild(const Node* Self) { return Self->Related(Self->Ptr ? Self->Ptr->LastChild : nullptr); }
	static Node Node_NextSibling(const Node* Self) { return Self->Related(Self->Ptr ? Self->Ptr->NextSibling : nullptr); }

	static Node Node_Child(const std::string& Name, const Node* Self)
	{
		if (!Self->Ptr) return Node();
		for (XmlNode* Child = Self->Ptr->FirstChild; Child; Child = Child->NextSibling)
			if (Child->Kind == NodeKind::Element and Child->Name == Name) return Self->Related(Child);
		return Node();
	}

	static std::string Node_Attribute(const std::string& Name, const std::string& Default, const Node* Self)
	{
		if (!Self->Ptr) return Default;
		for (const auto& [Key, Value] : Self->Ptr->Attributes)
			if (Key == Name) return Value;
		return Default;
	}

	static std::string Node_Content(const Node* Self)
	{
		if (!Self->Ptr) return {};
		for (XmlNode* Child = Self->Ptr->FirstChild; Child; Child = Child->NextSibling)
			if (Child->Kind == NodeKind::PCData or Child->Kind == NodeKind::CData) return Child->Value;
		return {};
	}

	void Registrar(asIScriptEngine* Engine)
	{
		Engine->SetDefaultNamespace("XML");
		Engine->RegisterObjectType("Node", sizeof(Node), asOBJ_VALUE | asGetTypeTraits<Node>());
		Engine->RegisterObjectType("Document", 0, asOBJ_REF);

		Engine->RegisterObjectBehaviour("Node", asBEHAVE_CONSTRUCT, "void f()", asFUNCTION(Node_Construct), asCALL_CDECL_OBJLAST);
		Engine->RegisterObjectBehaviour("Node", asBEHAVE_CONSTRUCT, "void f(const XML::Node&in)", asFUNCTION(Node_ConstructCopy), asCALL_CDECL_OBJLAST);
		Engine->RegisterObjectBehaviour("Node", asBEHAVE_DESTRUCT, "void f()", asFUNCTION(Node_Destruct), asCALL_CDECL_OBJLAST);
		Engine->RegisterObjectMethod("Node", "XML::Node& opAssign(const XML::Node&in)", asFUNCTION(Node_Assign), asCALL_CDECL_OBJLAST);
		Engine->RegisterObjectMethod("Node", "bool opImplConv() const", asFUNCTION(Node_ImplConv), asCALL_CDECL_OBJLAST);
		Engine->RegisterObjectMethod("Node", "string Name() const", asFUNCTION(Node_Name), asCALL_CDECL_OBJLAST);
		Engine->RegisterObjectMethod("Node", "XML::Node FirstChild() const", asFUNCTION(Node_FirstChild), asCALL_CDECL_OBJLAST);
		Engine->RegisterObjectMethod("Node", "XML::Node LastChild() const", asFUNCTION(Node_LastChild), asCALL_CDECL_OBJLAST);
		Engine->RegisterObjectMethod("Node", "XML::Node Child(const string&in name) const", asFUNCTION(Node_Child), asCALL_CDECL_OBJLAST);
		Engine->RegisterObjectMethod("Node", "XML::Node NextSibling() const", asFUNCTION(Node_NextSibling), asCALL_CDECL_OBJLAST);
		Engine->RegisterObjectMethod("Node", "string Attribute(const string&in name, const string&in def = \"\") const", asFUNCTION(Node_Attribute), asCALL_CDECL_OBJLAST);
		Engine->RegisterObjectMethod("Node", "string Content() const", asFUNCTION(Node_Content), asCALL_CDECL_OBJLAST);

		Engine->RegisterObjectBehaviour("Document", asBEHAVE_FACTORY, "XML::Document@ f()", asFUNCTION(Document_Factory), asCALL_CDECL);
		Engine->RegisterObjectBehaviour("Document", asBEHAVE_FACTORY, "XML::Document@ f(const string&in xml)", asFUNCTION(Document_FactoryXml), asCALL_CDECL);
		Engine->RegisterObjectBehaviour("Document", asBEHAVE_ADDREF, "void f()", asMETHOD(Document, AddRef), asCALL_THISCALL);
		Engine->RegisterObjectBehaviour("Document", asBEHAVE_RELEASE, "void f()", asMETHOD(Document, Release), asCALL_THISCALL);
		Engine->RegisterObjectMethod("Document", "void LoadString(const string&in xml)", asFUNCTION(Document_LoadString), asCALL_CDECL_OBJLAST);
		Engine->RegisterObjectMethod("Document", "XML::Node Root()", asFUNCTION(Document_Root), asCALL_CDECL_OBJLAST);

		Engine->SetDefaultNamespace("");
	}
}

namespace TwinkieX::XML
{
	namespace GX = Gecko::Exports::Xml;

	static GX::Node Unwrap(void* Ptr, void* Doc)
	{
		return GX::Node((GX::XmlNode*)Ptr, (GX::Document*)Doc);
	}

	Node::Node() : Ptr(nullptr), Doc(nullptr) {}

	Node::Node(void* NodePtr, void* DocPtr) : Ptr(NodePtr), Doc(NodePtr ? DocPtr : nullptr)
	{
		if (Doc) ((GX::Document*)Doc)->AddRef();
	}

	Node::Node(const Node& Other) : Node(Other.Ptr, Other.Doc) {}

	Node& Node::operator=(const Node& Other)
	{
		if (Other.Doc) ((GX::Document*)Other.Doc)->AddRef();
		if (Doc) ((GX::Document*)Doc)->Release();
		Ptr = Other.Ptr;
		Doc = Other.Doc;
		return *this;
	}

	Node::~Node()
	{
		if (Doc) ((GX::Document*)Doc)->Release();
	}

	std::string Node::Name() const { GX::Node Self = Unwrap(Ptr, Doc); return GX::Node_Name(&Self); }
	Node Node::FirstChild() const { GX::Node Self = Unwrap(Ptr, Doc); GX::Node Out = GX::Node_FirstChild(&Self); return Node(Out.Ptr, Out.Doc); }
	Node Node::LastChild() const { GX::Node Self = Unwrap(Ptr, Doc); GX::Node Out = GX::Node_LastChild(&Self); return Node(Out.Ptr, Out.Doc); }
	Node Node::Child(const std::string& Name) const { GX::Node Self = Unwrap(Ptr, Doc); GX::Node Out = GX::Node_Child(Name, &Self); return Node(Out.Ptr, Out.Doc); }
	Node Node::NextSibling() const { GX::Node Self = Unwrap(Ptr, Doc); GX::Node Out = GX::Node_NextSibling(&Self); return Node(Out.Ptr, Out.Doc); }
	std::string Node::Attribute(const std::string& Name, const std::string& Default) const { GX::Node Self = Unwrap(Ptr, Doc); return GX::Node_Attribute(Name, Default, &Self); }
	std::string Node::Content() const { GX::Node Self = Unwrap(Ptr, Doc); return GX::Node_Content(&Self); }

	Document::Document() : Impl(new GX::Document()) {}
	Document::~Document() { ((GX::Document*)Impl)->Release(); }

	bool Document::LoadString(const std::string& Xml)
	{
		return ((GX::Document*)Impl)->Load(Xml);
	}

	Node Document::Root()
	{
		GX::Document* Self = (GX::Document*)Impl;
		return Node(Self->RootNode, Self);
	}
}
