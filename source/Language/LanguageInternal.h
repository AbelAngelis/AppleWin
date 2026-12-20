#pragma once

// Shared between Language.cpp (texts) and LanguageUI.cpp (windows)

namespace Lang
{
	void SetCurrentLanguage(Language lang);

	// Finds 'text' (in any language, or a key) and returns it in the current language
	bool TranslateAnyText(const std::string& text, std::string& translated);

	std::string WideToAcp(const std::wstring& text);
}
