#pragma once

#include <format>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

// Player-facing text, translated through Skyrim-style translation files
// (Interface/Translations/AtelierAlchemy_<LANGUAGE>.txt: "$KEY<Tab>text" lines). The English
// text stays in the code as the fallback; tools/i18n.py collects it into the English file.
namespace atelier
{
	// "$KEY<Tab>text" lines of a translation file: UTF-16 LE/BE with a BOM (the game's format)
	// or UTF-8. Values come back as UTF-8, with \n, \t and \\ unescaped. Other lines are skipped.
	std::vector<std::pair<std::string, std::string>> ParseTranslations(std::string_view a_bytes);

	// Replaces the active translations (later entries win). Not thread-safe: called once at load.
	void SetTranslations(std::unordered_map<std::string, std::string> a_table);
	[[nodiscard]] const std::unordered_map<std::string, std::string>& Translations();

	// The translation of a_key, or a_english when there is none.
	[[nodiscard]] std::string Tr(std::string_view a_key, std::string_view a_english);

	// The translation of a_key, or nullptr.
	[[nodiscard]] const std::string* FindTranslation(std::string_view a_key);

	// Formatted text: a translation uses the same std::format placeholders as the English
	// ("{}", or "{0}" "{1}" to reorder them). A translation that doesn't format falls back
	// to the English text.
	template <class... Args>
		requires(sizeof...(Args) > 0)
	[[nodiscard]] std::string Tr(std::string_view a_key, std::format_string<Args...> a_english, Args&&... a_args)
	{
		if (const auto* text = FindTranslation(a_key)) {
			try {
				return std::vformat(*text, std::make_format_args(a_args...));
			} catch (const std::format_error&) {
			}
		}
		return std::format(a_english, std::forward<Args>(a_args)...);
	}

	// Lower-case ASCII letters and digits, runs of spaces/-/_ as "_", everything else dropped
	// ("Giant's Toe" -> giants_toe). Builds the keys of data text, e.g. $AA_Category_animal_parts.
	[[nodiscard]] std::string Slugify(std::string_view a_name);
}
