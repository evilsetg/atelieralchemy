#include "core/Text.h"

#include <cctype>

namespace atelier
{
	namespace
	{
		std::unordered_map<std::string, std::string> g_translations;

		void AppendUtf8(std::string& a_out, char32_t a_cp)
		{
			if (a_cp < 0x80) {
				a_out.push_back(static_cast<char>(a_cp));
			} else if (a_cp < 0x800) {
				a_out.push_back(static_cast<char>(0xC0 | (a_cp >> 6)));
				a_out.push_back(static_cast<char>(0x80 | (a_cp & 0x3F)));
			} else if (a_cp < 0x10000) {
				a_out.push_back(static_cast<char>(0xE0 | (a_cp >> 12)));
				a_out.push_back(static_cast<char>(0x80 | ((a_cp >> 6) & 0x3F)));
				a_out.push_back(static_cast<char>(0x80 | (a_cp & 0x3F)));
			} else {
				a_out.push_back(static_cast<char>(0xF0 | (a_cp >> 18)));
				a_out.push_back(static_cast<char>(0x80 | ((a_cp >> 12) & 0x3F)));
				a_out.push_back(static_cast<char>(0x80 | ((a_cp >> 6) & 0x3F)));
				a_out.push_back(static_cast<char>(0x80 | (a_cp & 0x3F)));
			}
		}

		std::string Utf16ToUtf8(std::string_view a_bytes, bool a_bigEndian)
		{
			std::string out;
			out.reserve(a_bytes.size() / 2);
			const auto unit = [&](std::size_t i) -> char32_t {
				const auto lo = static_cast<unsigned char>(a_bytes[i + (a_bigEndian ? 1 : 0)]);
				const auto hi = static_cast<unsigned char>(a_bytes[i + (a_bigEndian ? 0 : 1)]);
				return static_cast<char32_t>(lo | (hi << 8));
			};
			for (std::size_t i = 0; i + 1 < a_bytes.size(); i += 2) {
				char32_t cp = unit(i);
				if (cp >= 0xD800 && cp < 0xDC00 && i + 3 < a_bytes.size()) {
					const char32_t low = unit(i + 2);
					if (low >= 0xDC00 && low < 0xE000) {
						cp = 0x10000 + ((cp - 0xD800) << 10) + (low - 0xDC00);
						i += 2;
					}
				}
				AppendUtf8(out, cp);
			}
			return out;
		}

		std::string Unescape(std::string_view a_text)
		{
			std::string out;
			out.reserve(a_text.size());
			for (std::size_t i = 0; i < a_text.size(); ++i) {
				if (a_text[i] == '\\' && i + 1 < a_text.size()) {
					switch (a_text[i + 1]) {
					case 'n':
						out.push_back('\n');
						++i;
						continue;
					case 't':
						out.push_back('\t');
						++i;
						continue;
					case '\\':
						out.push_back('\\');
						++i;
						continue;
					default:
						break;
					}
				}
				out.push_back(a_text[i]);
			}
			return out;
		}
	}

	std::vector<std::pair<std::string, std::string>> ParseTranslations(std::string_view a_bytes)
	{
		std::string text;
		if (a_bytes.starts_with("\xFF\xFE")) {
			text = Utf16ToUtf8(a_bytes.substr(2), false);
		} else if (a_bytes.starts_with("\xFE\xFF")) {
			text = Utf16ToUtf8(a_bytes.substr(2), true);
		} else {
			text = a_bytes.starts_with("\xEF\xBB\xBF") ? a_bytes.substr(3) : a_bytes;
		}

		std::vector<std::pair<std::string, std::string>> out;
		std::string_view                                  rest = text;
		while (!rest.empty()) {
			const auto       end = rest.find('\n');
			std::string_view line = rest.substr(0, end);
			rest = end == std::string_view::npos ? std::string_view{} : rest.substr(end + 1);
			if (line.ends_with('\r')) {
				line.remove_suffix(1);
			}
			const auto tab = line.find('\t');
			if (!line.starts_with('$') || tab == std::string_view::npos) {
				continue;
			}
			auto value = line.substr(tab + 1);
			while (value.starts_with('\t')) {
				value.remove_prefix(1);
			}
			out.emplace_back(std::string(line.substr(0, tab)), Unescape(value));
		}
		return out;
	}

	void SetTranslations(std::unordered_map<std::string, std::string> a_table)
	{
		g_translations = std::move(a_table);
	}

	const std::unordered_map<std::string, std::string>& Translations()
	{
		return g_translations;
	}

	const std::string* FindTranslation(std::string_view a_key)
	{
		if (g_translations.empty()) {
			return nullptr;
		}
		const auto it = g_translations.find(std::string(a_key));
		return it != g_translations.end() ? &it->second : nullptr;
	}

	std::string Tr(std::string_view a_key, std::string_view a_english)
	{
		const auto* text = FindTranslation(a_key);
		return text ? *text : std::string(a_english);
	}

	std::string Slugify(std::string_view a_name)
	{
		std::string out;
		for (const unsigned char c : a_name) {
			if (c < 0x80 && std::isalnum(c)) {
				out.push_back(static_cast<char>(std::tolower(c)));
			} else if ((c == ' ' || c == '-' || c == '_') && !out.empty() && out.back() != '_') {
				out.push_back('_');
			}
		}
		while (!out.empty() && out.back() == '_') {
			out.pop_back();
		}
		return out;
	}
}
