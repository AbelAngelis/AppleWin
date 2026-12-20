#pragma once

// User interface language: translates the dialogs, menus and lists, and
// supplies the translated texts used by the code (printer dialogs and messages).

namespace Lang
{
	enum Language
	{
		LANG_EN,
		LANG_PT,
		LANG_IT,
		LANG_ES,
		LANG_FR,
		LANG_DE,
		LANG_NL,
		LANG_RU,
		LANG_PL,
		LANG_NUM
	};

	void Initialize(HINSTANCE hInstance);	// call once, on the GUI thread
	void Uninitialize(void);

	Language GetLanguage(void);
	void SetLanguage(Language lang);		// saves it and translates the open windows

	// Translated text for a key (or source text). Unknown keys return the key itself.
	std::string Text(const char* key);			// UTF-8
	std::wstring TextW(const char* key);		// UTF-16
	// For lists that mix UI texts with names (disks, cards): translated if known, else ANSI code page
	std::wstring TextOrAcpW(const char* text);

	// Encoding helpers
	std::wstring Utf8ToWide(const std::string& text);
	std::string WideToUtf8(const std::wstring& text);
	std::string AcpToUtf8(const std::string& text);	// Windows ANSI code page (paths, disk names)

	// Translate a window (dialog) and all its child controls
	void TranslateWindow(HWND hwnd);
	void TranslateMenu(HMENU menu);
	void FitComboDropWidth(HWND combo);	// the open list as wide as its longest item

	// Language button of the main window: its bitmap (flag + code) and its menu.
	// ShowLanguageMenu returns true when the user chose another language.
	HBITMAP CreateLanguageButtonBitmap(int size);
	bool ShowLanguageMenu(HWND owner, int x, int y);
	void DrawFlag(HDC dc, const RECT& rc, Language lang);

	// Registered message sent to the open dialogs after the language changes
	UINT GetLanguageChangedMessage(void);
}
