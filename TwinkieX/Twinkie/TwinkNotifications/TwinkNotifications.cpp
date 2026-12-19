#include "pch.h"
#include <Twinkie/TwinkNotifications/TwinkNotifications.h>
#include <Twinkie/TwinkUi/TwinkUi.h>
#include <chrono>
#include <mutex>

struct TwinkNotification
{
	std::string Header;
	std::string Text;
	ImVec4 Background;
	bool HasBackground = false;
	std::chrono::steady_clock::time_point Start;
	std::chrono::milliseconds Duration;
};

static std::mutex s_NotificationsLock;
static std::vector<TwinkNotification> s_Notifications;

static void AddNotification(const std::string& Header, const std::string& Text, const ImVec4* Background, int TimeMs)
{
	TwinkNotification New;
	New.Header = Header;
	New.Text = Text;
	New.HasBackground = Background != nullptr;
	New.Background = Background ? ImVec4(Background->x, Background->y, Background->z, 1.0f) : ImVec4();
	New.Start = std::chrono::steady_clock::now();
	New.Duration = std::chrono::milliseconds(ImMax(TimeMs, 0));

	std::lock_guard Lock(s_NotificationsLock);
	s_Notifications.push_back(std::move(New));
}

void ShowNotification(const std::string& Header, int TimeMs)
{
	AddNotification(Header, "", nullptr, TimeMs);
}

void ShowNotification(const std::string& Header, const std::string& Text, int TimeMs)
{
	AddNotification(Header, Text, nullptr, TimeMs);
}

void ShowNotification(const std::string& Header, const std::string& Text, const ImVec4& Background, int TimeMs)
{
	AddNotification(Header, Text, &Background, TimeMs);
}

void TwinkUiState::RenderNotifications()
{
	if (not ImGui::GetCurrentContext()) return;

	using namespace ImGui;

	std::lock_guard Lock(s_NotificationsLock);
	auto Now = std::chrono::steady_clock::now();
	std::erase_if(s_Notifications, [Now](const TwinkNotification& Item) { return Now - Item.Start >= Item.Duration; });
	if (s_Notifications.empty()) return;

	const ImGuiViewport* Viewport = GetMainViewport();
	float Scale = UiMgr ? UiMgr->UiScale : 1.0f;
	float Padding = 10.0f * Scale;
	float Width = 320.0f * Scale;
	float Y = Viewport->WorkPos.y + Padding;
	int Flags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoInputs | ImGuiWindowFlags_NoNav | ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoDocking | ImGuiWindowFlags_AlwaysAutoResize;

	for (size_t Idx = 0; Idx < s_Notifications.size(); Idx++)
	{
		const TwinkNotification& Item = s_Notifications[Idx];
		float Elapsed = std::chrono::duration<float>(Now - Item.Start).count();
		float Remaining = std::chrono::duration<float>(Item.Duration).count() - Elapsed;
		float Alpha = ImClamp(ImMin(Elapsed / 0.15f, Remaining / 0.3f), 0.0f, 1.0f);

		SetNextWindowPos(ImVec2(Viewport->WorkPos.x + Padding, Y), ImGuiCond_Always);
		SetNextWindowSizeConstraints(ImVec2(Width, 0.0f), ImVec2(Width, FLT_MAX));
		PushStyleVar(ImGuiStyleVar_Alpha, Alpha);
		if (Item.HasBackground) PushStyleColor(ImGuiCol_WindowBg, Item.Background);

		std::string WindowName = std::format("##TwinkieXNotification{}", Idx);
		if (Begin(WindowName.c_str(), nullptr, Flags))
		{
			BringWindowToDisplayFront(GetCurrentWindow());
			if (not Item.Header.empty())
			{
				PushFont(nullptr, GetCurrentContext()->FontSizeBase * 1.15f);
				TextWrapped("%s", Item.Header.c_str());
				PopFont();
			}
			if (not Item.Text.empty()) TextWrapped("%s", Item.Text.c_str());
		}
		Y += GetWindowHeight() + Padding * 0.5f;
		End();

		if (Item.HasBackground) PopStyleColor();
		PopStyleVar();
	}
}
