#include "ui/Renderer.h"

#include "core/Text.h"
#include "game/Config.h"
#include "game/Database.h"
#include "game/Localization.h"
#include "ui/Input.h"
#include "ui/Menu.h"
#include "ui/Style.h"

#include <imgui.h>
#include <imgui_impl_dx11.h>

#include <d3d11.h>
#include <dxgi.h>

namespace ui::Renderer
{
	namespace
	{
		using Present_t = HRESULT(STDMETHODCALLTYPE*)(IDXGISwapChain*, UINT, UINT);

		Present_t            g_originalPresent{ nullptr };
		bool                 g_initialized{ false };
		bool                 g_failed{ false };
		ID3D11Device*        g_device{ nullptr };
		ID3D11DeviceContext* g_context{ nullptr };
		Clock::time_point    g_lastFrame{};
		ImFont*              g_largeFont{ nullptr };
		float                g_scale{ 1.0f };

		// What the bundled Alegreya Sans covers: Latin with its extensions, Greek, Cyrillic,
		// punctuation and a few symbols. (ImGui's default is Latin-1 only.)
		constexpr ImWchar kBaseRanges[] = { 0x0020, 0x024F, 0x0370, 0x03FF, 0x0400, 0x052F, 0x1E00, 0x1FFF, 0x2000, 0x206F, 0x20A0, 0x20CF,
			0x2100, 0x215F, 0x2190, 0x21FF, 0x2200, 0x22FF, 0x25A0, 0x25FF, 0 };

		ImVector<ImWchar> g_fallbackRanges;  // must outlive the font atlas

		bool NeedsFallback(std::string_view a_text)
		{
			for (const unsigned char c : a_text) {
				// U+3000 and up (CJK, kana, Hangul...) starts with a UTF-8 lead byte of 0xE3 or more.
				if (c >= 0xE3) {
					return true;
				}
			}
			return false;
		}

		// The font for letters the main font lacks: the INI's, the one the translation names
		// ("$AA_FallbackFont", a file in the mod's fonts folder), else a Windows font for the
		// game's language. Empty when the text needs none or nothing is found.
		std::string FallbackFontPath()
		{
			const auto& config = game::Config::Current();
			if (!config.fallbackFontPath.empty()) {
				return config.fallbackFontPath;
			}
			const auto& language = game::Localization::Language();
			const bool  cjk = language == "CHINESE" || language == "TRADITIONAL_CHINESE" || language == "JAPANESE" || language == "KOREAN";
			const bool  needed = cjk || std::ranges::any_of(atelier::Translations(), [](const auto& a_entry) { return NeedsFallback(a_entry.second); });
			if (!needed) {
				return {};
			}

			std::error_code ec;
			if (const auto* named = atelier::FindTranslation("$AA_FallbackFont"); named && !named->empty()) {
				const auto path = "Data/SKSE/Plugins/AtelierAlchemy/fonts/" + *named;
				if (std::filesystem::exists(path, ec)) {
					return path;
				}
				logger::warn("Font: the translation names {}, which doesn't exist", path);
			}

			std::vector<std::string_view> candidates;
			if (language == "JAPANESE") {
				candidates = { "YuGothM.ttc", "meiryo.ttc", "msgothic.ttc" };
			} else if (language == "TRADITIONAL_CHINESE") {
				candidates = { "msjh.ttc", "mingliu.ttc" };
			} else if (language == "KOREAN") {
				candidates = { "malgun.ttf", "gulim.ttc" };
			} else {
				candidates = { "msyh.ttc", "simsun.ttc", "YuGothM.ttc", "malgun.ttf" };
			}
			const char* windir = std::getenv("WINDIR");
			const auto  fonts = std::filesystem::path(windir && *windir ? windir : "C:\\Windows") / "Fonts";
			for (const auto name : candidates) {
				if (const auto path = fonts / name; std::filesystem::exists(path, ec)) {
					return path.string();
				}
			}
			logger::warn("Font: no font for {} text found in {}; set FallbackFontPath in AtelierAlchemy.ini", language, fonts.string());
			return {};
		}

		// Glyphs for the fallback font: every translated text and game name that is loaded,
		// plus the common characters of the language for names that show up later.
		const ImWchar* FallbackRanges()
		{
			ImFontGlyphRangesBuilder builder;
			const auto&              language = game::Localization::Language();
			auto&                    atlas = *ImGui::GetIO().Fonts;
			if (language == "JAPANESE") {
				builder.AddRanges(atlas.GetGlyphRangesJapanese());
			} else if (language == "CHINESE" || language == "TRADITIONAL_CHINESE") {
				builder.AddRanges(atlas.GetGlyphRangesChineseSimplifiedCommon());
			}
			for (const auto& [key, text] : atelier::Translations()) {
				builder.AddText(text.c_str());
			}
			const auto& db = game::Database::Get();
			for (const auto& [formID, profile] : db.IngredientProfiles()) {
				builder.AddText(profile.name.c_str());
			}
			for (const auto& [key, info] : db.Effects()) {
				builder.AddText(info.name.c_str());
			}
			g_fallbackRanges.clear();
			builder.BuildRanges(&g_fallbackRanges);
			return g_fallbackRanges.Data;
		}

		void AddFonts(const std::string& a_path, float a_size)
		{
			auto&       io = ImGui::GetIO();
			const auto  fallback = FallbackFontPath();
			const auto* ranges = fallback.empty() ? nullptr : FallbackRanges();
			const auto  add = [&](float a_px) {
				ImFont* font = io.Fonts->AddFontFromFileTTF(a_path.c_str(), a_px, nullptr, kBaseRanges);
				if (ranges) {
					ImFontConfig merge;
					merge.MergeMode = true;
					merge.OversampleH = 1;  // thousands of glyphs: keep the atlas small
					io.Fonts->AddFontFromFileTTF(fallback.c_str(), a_px, &merge, ranges);
				}
				return font;
			};
			add(a_size);
			g_largeFont = add(std::round(a_size * 1.6f));
			if (ranges) {
				logger::info("Font: merged {} for {} more glyph ranges", fallback, g_fallbackRanges.size() / 2);
			}
		}

		bool Initialize(IDXGISwapChain* a_swapChain)
		{
			DXGI_SWAP_CHAIN_DESC desc{};
			if (FAILED(a_swapChain->GetDesc(&desc)) ||
				FAILED(a_swapChain->GetDevice(__uuidof(ID3D11Device), reinterpret_cast<void**>(&g_device)))) {
				logger::error("Renderer: could not query the D3D11 device from the swap chain");
				return false;
			}
			g_device->GetImmediateContext(&g_context);

			IMGUI_CHECKVERSION();
			ImGui::CreateContext();
			auto& io = ImGui::GetIO();
			io.IniFilename = nullptr;
			io.LogFilename = nullptr;
			io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard | ImGuiConfigFlags_NavEnableGamepad;
			io.BackendFlags |= ImGuiBackendFlags_HasGamepad;

			const auto& config = game::Config::Current();
			const float height = static_cast<float>(desc.BufferDesc.Height > 0 ? desc.BufferDesc.Height : 1080);
			g_scale = std::clamp(height / 1080.0f, 0.75f, 3.0f) * config.uiScale;
			const float fontSize = config.fontSize > 0.0f ? config.fontSize * config.uiScale : std::round(20.0f * g_scale);

			std::error_code ec;
			if (!config.fontPath.empty() && std::filesystem::exists(config.fontPath, ec)) {
				AddFonts(config.fontPath, fontSize);
			} else {
				logger::warn("Font '{}' not found, using ImGui's built-in font", config.fontPath);
				ImFontConfig cfg;
				cfg.SizePixels = std::round(13.0f * g_scale);
				io.Fonts->AddFontDefault(&cfg);
				cfg.SizePixels = std::round(13.0f * g_scale * 1.6f);
				g_largeFont = io.Fonts->AddFontDefault(&cfg);
			}

			ApplyStyle(g_scale);

			if (!ImGui_ImplDX11_Init(g_device, g_context)) {
				logger::error("Renderer: ImGui DX11 backend failed to initialize");
				return false;
			}
			g_lastFrame = Clock::now();
			logger::info("Renderer: ImGui initialized ({}x{}, scale {:.2f})", desc.BufferDesc.Width, desc.BufferDesc.Height, g_scale);
			return true;
		}

		void RenderFrame(IDXGISwapChain* a_swapChain)
		{
			DXGI_SWAP_CHAIN_DESC desc{};
			a_swapChain->GetDesc(&desc);
			if (desc.BufferDesc.Width == 0 || desc.BufferDesc.Height == 0) {
				return;
			}

			auto&      io = ImGui::GetIO();
			const auto now = Clock::now();
			io.DeltaTime = std::clamp(std::chrono::duration<float>(now - g_lastFrame).count(), 1.0f / 1000.0f, 0.25f);
			g_lastFrame = now;
			io.DisplaySize = { static_cast<float>(desc.BufferDesc.Width), static_cast<float>(desc.BufferDesc.Height) };
			io.MouseDrawCursor = false;  // Menu::Draw paints its own cursor on top of everything

			ImGui_ImplDX11_NewFrame();
			ApplyQueuedInput();
			ImGui::NewFrame();
			Menu::Draw();
			ImGui::Render();
			UpdateTextInput(Menu::IsOpen() && io.WantTextInput);

			ID3D11Texture2D* backBuffer = nullptr;
			if (FAILED(a_swapChain->GetBuffer(0, __uuidof(ID3D11Texture2D), reinterpret_cast<void**>(&backBuffer)))) {
				return;
			}
			ID3D11RenderTargetView* rtv = nullptr;
			const HRESULT           hr = g_device->CreateRenderTargetView(backBuffer, nullptr, &rtv);
			backBuffer->Release();
			if (FAILED(hr)) {
				return;
			}

			ID3D11RenderTargetView* oldTargets[D3D11_SIMULTANEOUS_RENDER_TARGET_COUNT]{};
			ID3D11DepthStencilView* oldDepth = nullptr;
			g_context->OMGetRenderTargets(D3D11_SIMULTANEOUS_RENDER_TARGET_COUNT, oldTargets, &oldDepth);

			g_context->OMSetRenderTargets(1, &rtv, nullptr);
			ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());

			g_context->OMSetRenderTargets(D3D11_SIMULTANEOUS_RENDER_TARGET_COUNT, oldTargets, oldDepth);
			for (auto* target : oldTargets) {
				if (target) {
					target->Release();
				}
			}
			if (oldDepth) {
				oldDepth->Release();
			}
			rtv->Release();
		}

		HRESULT STDMETHODCALLTYPE HookedPresent(IDXGISwapChain* a_swapChain, UINT a_syncInterval, UINT a_flags)
		{
			if (!g_failed && Menu::ShouldRender()) {
				if (!g_initialized) {
					g_initialized = Initialize(a_swapChain);
					g_failed = !g_initialized;
				}
				if (g_initialized) {
					RenderFrame(a_swapChain);
				}
			} else if (g_initialized) {
				g_lastFrame = Clock::now();
			}
			return g_originalPresent(a_swapChain, a_syncInterval, a_flags);
		}
	}

	bool Install()
	{
		const auto window = RE::BSGraphics::Renderer::GetCurrentRenderWindow();
		if (!window || !window->swapChain) {
			logger::critical("Renderer: no swap chain available - the Atelier menu cannot be shown");
			return false;
		}

		auto*       swapChain = reinterpret_cast<IDXGISwapChain*>(window->swapChain);
		auto**      vtable = *reinterpret_cast<void***>(swapChain);
		constexpr std::size_t kPresentIndex = 8;

		g_originalPresent = reinterpret_cast<Present_t>(vtable[kPresentIndex]);
		const auto hook = reinterpret_cast<void*>(&HookedPresent);
		REL::safe_write(reinterpret_cast<std::uintptr_t>(&vtable[kPresentIndex]), &hook, sizeof(hook));
		logger::info("Renderer: hooked IDXGISwapChain::Present");
		return true;
	}

	ImFont* LargeFont()
	{
		return g_largeFont;
	}

	float Scale()
	{
		return g_scale;
	}
}
