#include "pch.h"

#include "ImGuiTMText.h"

namespace ImGui
{
	bool FormatState::ApplyFormatSpecifier(const TrackmaniaText::FormatSpecifier& Specifier)
	{
		using namespace TrackmaniaText;

		switch (Specifier.Type)
		{
		case FormatSpecifierType_Bold:
			this->Bold = !this->Bold;
			break;
		case FormatSpecifierType_Italic:
			this->Italic = !this->Italic;
			break;
		case FormatSpecifierType_ForceUpper:
			this->ForceUpper = !this->ForceUpper;
			break;
		case FormatSpecifierType_Shadow:
			this->Shadow = !this->Shadow;
			break;
		case FormatSpecifierType_Narrow:
			this->Narrow = !this->Narrow;
			break;
		case FormatSpecifierType_Wide:
			this->Wide = !this->Wide;
			break;
		case FormatSpecifierType_Color:
		{
			uint32_t Channels[3] = {};
			for (size_t Channel = 0; Channel < 3; Channel++)
			{
				size_t CharIdx = Channel + 1;
				char Char = CharIdx < Specifier.Code.length() ? Specifier.Code[CharIdx] : '0';
				uint32_t Nibble = 0;
				if (Char >= '0' and Char <= '9') Nibble = (uint32_t)(Char - '0');
				else if (Char >= 'a' and Char <= 'f') Nibble = (uint32_t)(Char - 'a' + 10);
				else if (Char >= 'A' and Char <= 'F') Nibble = (uint32_t)(Char - 'A' + 10);
				Channels[Channel] = Nibble * 17;
			}
			this->Color = IM_COL32(Channels[0], Channels[1], Channels[2], 255);
			break;
		}
		default:
			return false;
		}

		return true;
	}

	void FormatChunk::Render()
	{
		// TODO: Rest of format specifiers

		std::string RenderedString = String;
		if (State.ForceUpper) std::transform(String.begin(), String.end(), String.begin(), ::toupper);

		PushStyleColor(ImGuiCol_Text, ColorConvertU32ToFloat4(State.Color));

		TextUnformatted(String.c_str(), String.c_str() + String.length());

		PopStyleColor();
	}

	FormatGroup& GetFormatGroup()
	{
		static FormatGroup Group;
		return Group;
	}

	void BeginFormattingGroup()
	{
		GetFormatGroup() = {};
		GetFormatGroup().Active = true;
	}

	void EndFormattingGroup()
	{
		GetFormatGroup() = {};
	}

    void TextTrackmania(const char* Text, TrackmaniaText::TextSyntax Syntax)
    {
        using namespace TrackmaniaText;
        ImGuiStyle& Style = GetStyle();

        FormatSpecifierSearchResult SearchResult = FindAllFormatSpecifiers(Text, Syntax);

        FormatState CurrentState;
        CurrentState.Color = ColorConvertFloat4ToU32(Style.Colors[ImGuiCol_Text]);
        std::vector<FormatState> StateStack;

        size_t Cursor = 0;
        bool IsFirstChunk = true;

        for (const auto& Specifier : SearchResult.Specifiers)
        {
            if (Specifier.Idx > Cursor)
            {
                std::string Part = SearchResult.OriginalText.substr(Cursor, Specifier.Idx - Cursor);

                if (!IsFirstChunk) SameLine(0, 0);
                FormatChunk{ CurrentState, Part }.Render();
                IsFirstChunk = false;
            }

            if (!CurrentState.ApplyFormatSpecifier(Specifier))
            {
                switch (Specifier.Type)
                {
                case FormatSpecifierType_ResetColor:
                    CurrentState.Color = ColorConvertFloat4ToU32(Style.Colors[ImGuiCol_Text]);
                    break;
                case FormatSpecifierType_ResetAll:
                    CurrentState = {};
                    CurrentState.Color = ColorConvertFloat4ToU32(Style.Colors[ImGuiCol_Text]);
                    break;
                case FormatSpecifierType_BracketBegin:
                    StateStack.push_back(CurrentState);
                    break;
                case FormatSpecifierType_BracketEnd:
                    if (!StateStack.empty()) {
                        CurrentState = StateStack.back();
                        StateStack.pop_back();
                    }
                    break;
				default:
					break;
                }
            }

            Cursor = Specifier.Idx;
        }

        if (Cursor < SearchResult.OriginalText.length())
        {
            std::string Remaining = SearchResult.OriginalText.substr(Cursor);

            if (!IsFirstChunk) SameLine(0, 0);
            FormatChunk{ CurrentState, Remaining }.Render();
        }
    }
}