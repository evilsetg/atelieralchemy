#pragma once

namespace game::Localization
{
	// Reads Data/Interface/Translations/AtelierAlchemy_ENGLISH.txt and, on top of it, the
	// file for the game's language (or the INI's Language). Call before Database::Load,
	// which translates the data with it.
	void Load();

	// Upper case, as in the file names: "ENGLISH", "GERMAN", "CHINESE"...
	[[nodiscard]] const std::string& Language();
}
