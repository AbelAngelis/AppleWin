/*
AppleWin : An Apple //e emulator for Windows

Copyright (C) 1994-1996, Michael O'Brien
Copyright (C) 1999-2001, Oliver Schmidt
Copyright (C) 2002-2005, Tom Charlesworth
Copyright (C) 2006-2019, Tom Charlesworth, Michael Pohoreski, Nick Westgate

AppleWin is free software; you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation; either version 2 of the License, or
(at your option) any later version.

AppleWin is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
GNU General Public License for more details.

You should have received a copy of the GNU General Public License
along with AppleWin; if not, write to the Free Software
Foundation, Inc., 59 Temple Place, Suite 330, Boston, MA  02111-1307  USA
*/

/* Description: User interface language - text lookup and encoding helpers
 *              (no window code here, so the printer test tool can use it too)
 *
 * Author: Various
 *
 */

#include "StdAfx.h"

#include "Language.h"
#include "LanguageInternal.h"
#include "LanguageTable.h"

#include <unordered_map>

namespace Lang
{

static Language g_language = LANG_EN;
static bool g_mapsBuilt = false;
static std::unordered_map<std::string, size_t> g_byKey;		// key -> table row
static std::unordered_map<std::string, size_t> g_byText;	// text in any language -> table row

static void BuildMaps(void)
{
	if (g_mapsBuilt)
		return;

	for (size_t row = 0; row < g_tableSize; row++)
		g_byKey.emplace(g_table[row].key, row);

	// Keys first, so a key always wins over a translation that happens to be equal
	for (size_t row = 0; row < g_tableSize; row++)
		g_byText.emplace(g_table[row].key, row);

	for (int lang = 0; lang < NUM_TABLE_LANGUAGES; lang++)
	{
		for (size_t row = 0; row < g_tableSize; row++)
			g_byText.emplace(g_table[row].text[lang], row);
	}

	g_mapsBuilt = true;
}

static const char* RowText(size_t row)
{
	const char* text = g_table[row].text[g_language];
	if (text == NULL || *text == 0)
		text = g_table[row].text[LANG_EN];
	return text;
}

static std::wstring ToWide(const std::string& text, UINT codePage);

Language GetLanguage(void)
{
	return g_language;
}

void SetCurrentLanguage(Language lang)
{
	if (lang >= LANG_EN && lang < LANG_NUM)
		g_language = lang;
}

std::string Text(const char* key)
{
	BuildMaps();

	auto it = g_byKey.find(key);
	if (it == g_byKey.end())
		return key;

	return RowText(it->second);
}

std::wstring TextW(const char* key)
{
	return Utf8ToWide(Text(key));
}

std::wstring TextOrAcpW(const char* text)
{
	BuildMaps();

	auto it = g_byKey.find(text);
	if (it == g_byKey.end())
		return ToWide(text, CP_ACP);

	return Utf8ToWide(RowText(it->second));
}

bool TranslateAnyText(const std::string& text, std::string& translated)
{
	BuildMaps();

	auto it = g_byText.find(text);
	if (it == g_byText.end())
		return false;

	translated = RowText(it->second);
	return true;
}

static std::wstring ToWide(const std::string& text, UINT codePage)
{
	if (text.empty())
		return std::wstring();

	const int len = MultiByteToWideChar(codePage, 0, text.c_str(), (int)text.size(), NULL, 0);
	std::wstring result(len, L'\0');
	MultiByteToWideChar(codePage, 0, text.c_str(), (int)text.size(), &result[0], len);
	return result;
}

static std::string FromWide(const std::wstring& text, UINT codePage)
{
	if (text.empty())
		return std::string();

	const int len = WideCharToMultiByte(codePage, 0, text.c_str(), (int)text.size(), NULL, 0, NULL, NULL);
	std::string result(len, '\0');
	WideCharToMultiByte(codePage, 0, text.c_str(), (int)text.size(), &result[0], len, NULL, NULL);
	return result;
}

std::wstring Utf8ToWide(const std::string& text)
{
	return ToWide(text, CP_UTF8);
}

std::string WideToUtf8(const std::wstring& text)
{
	return FromWide(text, CP_UTF8);
}

std::string AcpToUtf8(const std::string& text)
{
	return WideToUtf8(ToWide(text, CP_ACP));
}

std::string WideToAcp(const std::wstring& text)
{
	return FromWide(text, CP_ACP);
}

}
