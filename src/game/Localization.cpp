#include "game/Localization.h"

#include "core/Text.h"
#include "game/Config.h"

#include <fstream>

namespace game::Localization
{
	namespace
	{
		constexpr std::string_view kTranslationDir = "Data/Interface/Translations/";

		std::string g_language{ "ENGLISH" };

		std::string Upper(std::string_view a_text)
		{
			std::string out(a_text);
			std::ranges::transform(out, out.begin(), [](unsigned char c) { return static_cast<char>(std::toupper(c)); });
			return out;
		}

		std::string GameLanguage()
		{
			if (auto* ini = RE::INISettingCollection::GetSingleton()) {
				if (auto* setting = ini->GetSetting("sLanguage:General"); setting && setting->GetString() && *setting->GetString()) {
					return setting->GetString();
				}
			}
			return "ENGLISH";
		}

		// Adds the file's entries to a_table; false when there is no such file.
		bool Read(std::string_view a_language, std::unordered_map<std::string, std::string>& a_table)
		{
			const auto    path = std::format("{}AtelierAlchemy_{}.txt", kTranslationDir, a_language);
			std::ifstream file(path, std::ios::binary);
			if (!file) {
				return false;
			}
			const std::string bytes{ std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>() };
			const auto        entries = atelier::ParseTranslations(bytes);
			for (auto& [key, value] : entries) {
				a_table[key] = value;
			}
			logger::info("Translations: {} entries from {}", entries.size(), path);
			return true;
		}
	}

	void Load()
	{
		const auto& configured = Config::Current().language;
		g_language = Upper(configured.empty() ? GameLanguage() : configured);

		// English first, so a translation that lacks newer keys still shows the shipped text.
		std::unordered_map<std::string, std::string> table;
		if (!Read("ENGLISH", table)) {
			logger::warn("Translations: {}AtelierAlchemy_ENGLISH.txt is missing, using the built-in English text", kTranslationDir);
		}
		if (g_language != "ENGLISH" && !Read(g_language, table)) {
			logger::info("Translations: no AtelierAlchemy_{}.txt, showing English", g_language);
		}
		atelier::SetTranslations(std::move(table));
	}

	const std::string& Language()
	{
		return g_language;
	}
}
