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

/* Description: User interface language - translation of dialogs and menus,
 *              and the language selector (combo box with flags)
 *
 *              Every dialog created from AppleWin's resources is translated when it
 *              receives WM_INITDIALOG (thread hook), so the dialog code needs no changes.
 *
 * Author: Various
 *
 */

#include "StdAfx.h"

#include "Language.h"
#include "LanguageInternal.h"
#include "../Common.h"

#include <commctrl.h>

// From Registry.h (declared here to keep this module light)
bool RegLoadValue(const char* section, const char* key, bool peruser, uint32_t* value);	// LPCTSTR: AppleWin is built as MultiByte
void RegSaveString(const char* section, const char* key, bool peruser, const std::string& buffer);

namespace Lang
{

static HINSTANCE g_hInstance = NULL;
static HHOOK g_hook = NULL;
static UINT g_msgLanguageChanged = 0;

static const char REGVALUE_LANGUAGE[] = "Language";

static const wchar_t* const g_languageNames[LANG_NUM] =
{
	L"English", L"Português", L"Italiano", L"Español", L"Français",
	L"Deutsch", L"Nederlands", L"Русский", L"Polski"
};

static const wchar_t* const g_languageCodes[LANG_NUM] =
{
	L"EN", L"PT", L"IT", L"ES", L"FR", L"DE", L"NL", L"RU", L"PL"
};

//===========================================================================
// Window text

static std::wstring GetClass(HWND hwnd)
{
	wchar_t name[64] = {0};
	GetClassNameW(hwnd, name, 64);
	return name;
}

static std::wstring GetText(HWND hwnd)
{
	const int len = GetWindowTextLengthW(hwnd);
	std::wstring text(len + 1, L'\0');
	GetWindowTextW(hwnd, &text[0], len + 1);
	text.resize(wcslen(text.c_str()));
	return text;
}

static bool Translate(const std::wstring& text, std::wstring& translated)
{
	if (text.empty())
		return false;

	std::string utf8;
	if (!TranslateAnyText(WideToUtf8(text), utf8))
		return false;

	translated = Utf8ToWide(utf8);
	return translated != text;
}

// A window created by an ANSI function can only show the ANSI code page.
// Give it its class's Unicode window procedure (only if it is not subclassed).
static bool EnsureUnicode(HWND hwnd)
{
	if (IsWindowUnicode(hwnd))
		return true;

	char className[64] = {0};
	GetClassNameA(hwnd, className, 64);

	WNDCLASSEXA classA = {0};
	classA.cbSize = sizeof(classA);
	WNDCLASSEXW classW = {0};
	classW.cbSize = sizeof(classW);
	if (!GetClassInfoExA(NULL, className, &classA) || !GetClassInfoExW(NULL, Utf8ToWide(className).c_str(), &classW))
		return false;

	if ((WNDPROC)GetWindowLongPtrA(hwnd, GWLP_WNDPROC) != classA.lpfnWndProc)
		return false;	// subclassed: leave it alone

	SetWindowLongPtrW(hwnd, GWLP_WNDPROC, (LONG_PTR)classW.lpfnWndProc);
	return IsWindowUnicode(hwnd) != FALSE;
}

static void SetText(HWND hwnd, const std::wstring& text)
{
	if (EnsureUnicode(hwnd))
		SetWindowTextW(hwnd, text.c_str());
	else
		SetWindowTextA(hwnd, WideToAcp(text).c_str());
}

void FitComboDropWidth(HWND combo)
{
	HDC dc = GetDC(combo);
	HGDIOBJ old = SelectObject(dc, (HFONT)SendMessageW(combo, WM_GETFONT, 0, 0));
	int widest = 0;
	const int count = (int)SendMessageW(combo, CB_GETCOUNT, 0, 0);
	for (int i = 0; i < count; i++)
	{
		const int len = (int)SendMessageW(combo, CB_GETLBTEXTLEN, i, 0);
		if (len <= 0)
			continue;
		std::wstring text(len + 1, L'\0');
		SendMessageW(combo, CB_GETLBTEXT, i, (LPARAM)&text[0]);
		SIZE size = {0};
		GetTextExtentPoint32W(dc, text.c_str(), len, &size);
		if (size.cx > widest)
			widest = size.cx;
	}
	SelectObject(dc, old);
	ReleaseDC(combo, dc);

	RECT rc;
	GetWindowRect(combo, &rc);
	const int width = widest + GetSystemMetrics(SM_CXVSCROLL) + 2 * GetSystemMetrics(SM_CXEDGE) + 6;
	if (width > rc.right - rc.left)
		SendMessageW(combo, CB_SETDROPPEDWIDTH, width, 0);
}

static void TranslateComboBox(HWND combo)
{
	const LONG_PTR style = GetWindowLongPtrW(combo, GWL_STYLE);
	if ((style & (CBS_OWNERDRAWFIXED | CBS_OWNERDRAWVARIABLE)) && !(style & CBS_HASSTRINGS))
		return;

	const int count = (int)SendMessageW(combo, CB_GETCOUNT, 0, 0);
	std::vector<std::wstring> items(count > 0 ? count : 0);
	bool changed = false;
	for (int i = 0; i < count; i++)
	{
		const int len = (int)SendMessageW(combo, CB_GETLBTEXTLEN, i, 0);
		if (len <= 0)
			continue;
		std::wstring text(len + 1, L'\0');
		SendMessageW(combo, CB_GETLBTEXT, i, (LPARAM)&text[0]);
		text.resize(wcslen(text.c_str()));
		if (Translate(text, items[i]))
			changed = true;
	}

	if (!changed)
		return;

	EnsureUnicode(combo);
	COMBOBOXINFO info = {0};
	info.cbSize = sizeof(info);
	if (GetComboBoxInfo(combo, &info) && info.hwndList)
		EnsureUnicode(info.hwndList);

	const LRESULT selection = SendMessageW(combo, CB_GETCURSEL, 0, 0);
	for (int i = 0; i < count; i++)
	{
		if (items[i].empty())
			continue;
		const LRESULT data = SendMessageW(combo, CB_GETITEMDATA, i, 0);
		SendMessageW(combo, CB_DELETESTRING, i, 0);
		SendMessageW(combo, CB_INSERTSTRING, i, (LPARAM)items[i].c_str());
		SendMessageW(combo, CB_SETITEMDATA, i, data);
	}
	SendMessageW(combo, CB_SETCURSEL, selection, 0);
	FitComboDropWidth(combo);
}

static void TranslateTabControl(HWND tab)
{
	const int count = (int)SendMessageW(tab, TCM_GETITEMCOUNT, 0, 0);
	for (int i = 0; i < count; i++)
	{
		wchar_t buffer[128] = {0};
		TCITEMW item = {0};
		item.mask = TCIF_TEXT;
		item.pszText = buffer;
		item.cchTextMax = 128;
		if (!SendMessageW(tab, TCM_GETITEMW, i, (LPARAM)&item))
			continue;

		std::wstring translated;
		if (!Translate(buffer, translated))
			continue;

		item.pszText = (LPWSTR)translated.c_str();
		SendMessageW(tab, TCM_SETITEMW, i, (LPARAM)&item);
	}
}

// A translated text can be longer than the control: widen the control into the free
// space beside it (never over another control, nor out of its group box or the dialog)
static void GrowToFit(HWND hwnd)
{
	const std::wstring className = GetClass(hwnd);
	const LONG style = GetWindowLongW(hwnd, GWL_STYLE);
	const bool isStatic = _wcsicmp(className.c_str(), L"Static") == 0;
	int extra = 0;	// the part of the control that is not text
	bool rightAligned = false;
	bool centered = false;
	UINT format = DT_CALCRECT | DT_SINGLELINE;

	if (_wcsicmp(className.c_str(), L"Button") == 0)
	{
		const LONG type = style & BS_TYPEMASK;
		if (type == BS_GROUPBOX || (style & BS_MULTILINE) || type == BS_OWNERDRAW)
			return;
		const bool check = type == BS_CHECKBOX || type == BS_AUTOCHECKBOX || type == BS_RADIOBUTTON ||
			type == BS_AUTORADIOBUTTON || type == BS_3STATE || type == BS_AUTO3STATE;
		extra = check ? GetSystemMetrics(SM_CXMENUCHECK) + 6 : 12;
		rightAligned = check && (style & BS_LEFTTEXT) != 0;
	}
	else if (isStatic)
	{
		const LONG type = style & SS_TYPEMASK;
		if (type != SS_LEFT && type != SS_RIGHT && type != SS_CENTER && type != SS_LEFTNOWORDWRAP && type != SS_SIMPLE)
			return;
		if (style & SS_ELLIPSISMASK)
			return;
		if (style & SS_NOPREFIX)
			format |= DT_NOPREFIX;
		rightAligned = type == SS_RIGHT;
		centered = type == SS_CENTER;
		extra = 1;
	}
	else
	{
		return;
	}

	HWND parent = GetParent(hwnd);
	RECT rc;
	GetWindowRect(hwnd, &rc);
	MapWindowPoints(NULL, parent, (POINT*)&rc, 2);

	const std::wstring text = GetText(hwnd);
	HDC dc = GetDC(hwnd);
	HGDIOBJ oldFont = SelectObject(dc, (HFONT)SendMessageW(hwnd, WM_GETFONT, 0, 0));
	TEXTMETRICW tm = {0};
	GetTextMetricsW(dc, &tm);
	RECT textRect = { 0, 0, 0, 0 };
	DrawTextW(dc, text.c_str(), -1, &textRect, format);
	SelectObject(dc, oldFont);
	ReleaseDC(hwnd, dc);

	if (isStatic && rc.bottom - rc.top >= 2 * tm.tmHeight)
		return;	// a multi-line label wraps by itself

	const int needed = textRect.right + extra;
	if (needed <= rc.right - rc.left)
		return;

	RECT client;
	GetClientRect(parent, &client);
	int limitLeft = client.left + 4, limitRight = client.right - 4;
	HWND blockerRight = NULL;	// the control that stops the growth to the right

	for (HWND other = GetWindow(parent, GW_CHILD); other; other = GetWindow(other, GW_HWNDNEXT))
	{
		if (other == hwnd || !(GetWindowLongW(other, GWL_STYLE) & WS_VISIBLE))
			continue;
		RECT r;
		GetWindowRect(other, &r);
		MapWindowPoints(NULL, parent, (POINT*)&r, 2);

		const bool groupBox = GetClass(other) == L"Button" && (GetWindowLongW(other, GWL_STYLE) & BS_TYPEMASK) == BS_GROUPBOX;
		if (groupBox && r.left <= rc.left && r.right >= rc.right && r.top <= rc.top && r.bottom >= rc.bottom)
		{
			if (r.left + 6 > limitLeft)
				limitLeft = r.left + 6;
			if (r.right - 6 < limitRight)
				limitRight = r.right - 6;
			continue;
		}

		if (r.top >= rc.bottom || r.bottom <= rc.top)
			continue;	// not on the same line
		if (r.left >= rc.right - 2 && r.left - 3 < limitRight)
		{
			limitRight = r.left - 3;
			blockerRight = other;
		}
		if (r.right <= rc.left + 2 && r.right + 3 > limitLeft)
			limitLeft = r.right + 3;
	}

	// A label followed by a list or a text field: move the field's left edge to make room
	// (up to 30% of its width)
	if (!rightAligned && !centered && blockerRight && rc.left + needed > limitRight)
	{
		const std::wstring blockerClass = GetClass(blockerRight);
		if (_wcsicmp(blockerClass.c_str(), L"ComboBox") == 0 || _wcsicmp(blockerClass.c_str(), L"Edit") == 0)
		{
			RECT b;
			GetWindowRect(blockerRight, &b);
			MapWindowPoints(NULL, parent, (POINT*)&b, 2);
			int shift = rc.left + needed - limitRight;
			const int maxShift = (b.right - b.left) * 3 / 10;
			if (shift > maxShift)
				shift = maxShift;
			SetWindowPos(blockerRight, NULL, b.left + shift, b.top, b.right - b.left - shift, b.bottom - b.top, SWP_NOZORDER | SWP_NOACTIVATE);
			limitRight += shift;
		}
	}

	int left = rc.left, right = rc.right;
	if (centered)
	{
		const int half = (needed - (rc.right - rc.left) + 1) / 2;
		left = (rc.left - half > limitLeft) ? rc.left - half : limitLeft;
		right = (rc.right + half < limitRight) ? rc.right + half : limitRight;
	}
	else if (rightAligned)
		left = (rc.right - needed > limitLeft) ? rc.right - needed : limitLeft;
	else
		right = (rc.left + needed < limitRight) ? rc.left + needed : limitRight;

	if (left < rc.left || right > rc.right)
		SetWindowPos(hwnd, NULL, left, rc.top, right - left, rc.bottom - rc.top, SWP_NOZORDER | SWP_NOACTIVATE);
}

static void TranslateControl(HWND hwnd)
{
	const std::wstring className = GetClass(hwnd);

	if (_wcsicmp(className.c_str(), L"Edit") == 0 || _wcsicmp(className.c_str(), L"ComboLBox") == 0)
		return;	// user data

	if (_wcsicmp(className.c_str(), L"ComboBox") == 0)
	{
		TranslateComboBox(hwnd);
		return;
	}

	if (_wcsicmp(className.c_str(), WC_TABCONTROLW) == 0)
	{
		TranslateTabControl(hwnd);
		return;
	}

	std::wstring translated;
	if (Translate(GetText(hwnd), translated))
	{
		SetText(hwnd, translated);
		GrowToFit(hwnd);
	}
}

static BOOL CALLBACK TranslateChildProc(HWND hwnd, LPARAM)
{
	TranslateControl(hwnd);
	return TRUE;
}

void TranslateWindow(HWND hwnd)
{
	std::wstring translated;
	if (Translate(GetText(hwnd), translated))
		SetText(hwnd, translated);

	EnumChildWindows(hwnd, TranslateChildProc, 0);
}

void TranslateMenu(HMENU menu)
{
	const int count = GetMenuItemCount(menu);
	for (int i = 0; i < count; i++)
	{
		wchar_t buffer[256] = {0};
		MENUITEMINFOW info = {0};
		info.cbSize = sizeof(info);
		info.fMask = MIIM_STRING | MIIM_SUBMENU | MIIM_FTYPE;
		info.dwTypeData = buffer;
		info.cch = 256;
		if (!GetMenuItemInfoW(menu, i, TRUE, &info))
			continue;

		if (info.hSubMenu)
			TranslateMenu(info.hSubMenu);

		if (info.fType & (MFT_SEPARATOR | MFT_BITMAP | MFT_OWNERDRAW))
			continue;

		std::wstring translated;
		if (!Translate(buffer, translated))
			continue;

		MENUITEMINFOW change = {0};
		change.cbSize = sizeof(change);
		change.fMask = MIIM_STRING;
		change.dwTypeData = (LPWSTR)translated.c_str();
		SetMenuItemInfoW(menu, i, TRUE, &change);
	}
}

//===========================================================================
// Flags (drawn with GDI: Windows has no flag glyphs)

static void FillColor(HDC dc, int left, int top, int right, int bottom, COLORREF color)
{
	RECT rc = { left, top, right, bottom };
	HBRUSH brush = CreateSolidBrush(color);
	FillRect(dc, &rc, brush);
	DeleteObject(brush);
}

static void Stripes(HDC dc, const RECT& rc, bool vertical, const COLORREF* colors, const int* weights, int count)
{
	int total = 0;
	for (int i = 0; i < count; i++)
		total += weights[i];

	const int size = vertical ? rc.right - rc.left : rc.bottom - rc.top;
	int done = 0;
	for (int i = 0; i < count; i++)
	{
		const int from = MulDiv(size, done, total);
		done += weights[i];
		const int to = MulDiv(size, done, total);
		if (vertical)
			FillColor(dc, rc.left + from, rc.top, rc.left + to, rc.bottom, colors[i]);
		else
			FillColor(dc, rc.left, rc.top + from, rc.right, rc.top + to, colors[i]);
	}
}

static void DrawFlagUSA(HDC dc, const RECT& rc)
{
	const COLORREF red = RGB(178, 34, 52), white = RGB(255, 255, 255), blue = RGB(60, 59, 110);
	COLORREF colors[13];
	int weights[13];
	for (int i = 0; i < 13; i++)
	{
		colors[i] = (i % 2) ? white : red;
		weights[i] = 1;
	}
	Stripes(dc, rc, false, colors, weights, 13);

	const int width = rc.right - rc.left, height = rc.bottom - rc.top;
	const int cantonRight = rc.left + width * 2 / 5;
	const int cantonBottom = rc.top + MulDiv(height, 7, 13);
	FillColor(dc, rc.left, rc.top, cantonRight, cantonBottom, blue);

	// a few stars, as dots
	for (int y = rc.top + 1; y < cantonBottom - 1; y += 2)
	{
		for (int x = rc.left + 1 + ((y - rc.top) / 2) % 2; x < cantonRight - 1; x += 2)
			SetPixel(dc, x, y, white);
	}
}

static void DrawFlagBrazil(HDC dc, const RECT& rc)
{
	const int width = rc.right - rc.left, height = rc.bottom - rc.top;
	FillColor(dc, rc.left, rc.top, rc.right, rc.bottom, RGB(0, 156, 59));

	HPEN oldPen = (HPEN)SelectObject(dc, GetStockObject(NULL_PEN));

	HBRUSH yellow = CreateSolidBrush(RGB(255, 223, 0));
	HBRUSH oldBrush = (HBRUSH)SelectObject(dc, yellow);
	const int marginX = (width + 6) / 12, marginY = (height + 6) / 9;
	const int cx = rc.left + width / 2, cy = rc.top + height / 2;
	POINT diamond[4] =
	{
		{ cx, rc.top + marginY },
		{ rc.right - marginX, cy },
		{ cx, rc.bottom - marginY },
		{ rc.left + marginX, cy }
	};
	Polygon(dc, diamond, 4);

	HBRUSH blue = CreateSolidBrush(RGB(0, 39, 118));
	SelectObject(dc, blue);
	const int radius = height * 7 / 26 + 1;
	Ellipse(dc, cx - radius, cy - radius, cx + radius + 1, cy + radius + 1);

	SelectObject(dc, oldBrush);
	SelectObject(dc, oldPen);
	DeleteObject(yellow);
	DeleteObject(blue);

	// the white band across the globe
	for (int x = cx - radius + 1; x < cx + radius; x++)
		SetPixel(dc, x, cy - 1 + (x - cx) / (radius + 1), RGB(255, 255, 255));
}

void DrawFlag(HDC dc, const RECT& rc, Language lang)
{
	const COLORREF white = RGB(255, 255, 255);

	switch (lang)
	{
	case LANG_EN:
		DrawFlagUSA(dc, rc);
		break;
	case LANG_PT:
		DrawFlagBrazil(dc, rc);
		break;
	case LANG_IT:
		{
			const COLORREF c[] = { RGB(0, 146, 70), white, RGB(206, 43, 55) };
			const int w[] = { 1, 1, 1 };
			Stripes(dc, rc, true, c, w, 3);
		}
		break;
	case LANG_ES:
		{
			const COLORREF c[] = { RGB(170, 21, 27), RGB(241, 191, 0), RGB(170, 21, 27) };
			const int w[] = { 1, 2, 1 };
			Stripes(dc, rc, false, c, w, 3);
		}
		break;
	case LANG_FR:
		{
			const COLORREF c[] = { RGB(0, 85, 164), white, RGB(239, 65, 53) };
			const int w[] = { 1, 1, 1 };
			Stripes(dc, rc, true, c, w, 3);
		}
		break;
	case LANG_DE:
		{
			const COLORREF c[] = { RGB(0, 0, 0), RGB(221, 0, 0), RGB(255, 206, 0) };
			const int w[] = { 1, 1, 1 };
			Stripes(dc, rc, false, c, w, 3);
		}
		break;
	case LANG_NL:
		{
			const COLORREF c[] = { RGB(174, 28, 40), white, RGB(33, 70, 139) };
			const int w[] = { 1, 1, 1 };
			Stripes(dc, rc, false, c, w, 3);
		}
		break;
	case LANG_RU:
		{
			const COLORREF c[] = { white, RGB(0, 57, 166), RGB(213, 43, 30) };
			const int w[] = { 1, 1, 1 };
			Stripes(dc, rc, false, c, w, 3);
		}
		break;
	case LANG_PL:
		{
			const COLORREF c[] = { white, RGB(220, 20, 60) };
			const int w[] = { 1, 1 };
			Stripes(dc, rc, false, c, w, 2);
		}
		break;
	default:
		break;
	}

	HBRUSH frame = CreateSolidBrush(RGB(128, 128, 128));
	RECT border = { rc.left - 1, rc.top - 1, rc.right + 1, rc.bottom + 1 };
	FrameRect(dc, &border, frame);
	DeleteObject(frame);
}

//===========================================================================
// Language button (main window) and its menu

static void DrawFlagInset(HDC dc, int left, int top, int width, int height, Language lang)
{
	RECT rc = { left + 1, top + 1, left + width - 1, top + height - 1 };	// DrawFlag frames outside rc
	DrawFlag(dc, rc, lang);
}

// 32-bit bitmap with an opaque alpha channel (menus draw 32-bit bitmaps with alpha)
static HBITMAP CreateFlagBitmap(int width, int height, Language lang)
{
	BITMAPINFO bmi = {0};
	bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
	bmi.bmiHeader.biWidth = width;
	bmi.bmiHeader.biHeight = -height;	// top-down
	bmi.bmiHeader.biPlanes = 1;
	bmi.bmiHeader.biBitCount = 32;
	bmi.bmiHeader.biCompression = BI_RGB;

	void* bits = NULL;
	HBITMAP bitmap = CreateDIBSection(NULL, &bmi, DIB_RGB_COLORS, &bits, NULL, 0);
	if (!bitmap)
		return NULL;

	HDC dc = CreateCompatibleDC(NULL);
	HGDIOBJ old = SelectObject(dc, bitmap);
	DrawFlagInset(dc, 0, 0, width, height, lang);
	GdiFlush();
	SelectObject(dc, old);
	DeleteDC(dc);

	uint8_t* pixel = (uint8_t*)bits;
	for (int i = 0; i < width * height; i++)
		pixel[i * 4 + 3] = 0xFF;

	return bitmap;
}

HBITMAP CreateLanguageButtonBitmap(int size)
{
	HDC screen = GetDC(NULL);
	HDC dc = CreateCompatibleDC(screen);
	HBITMAP bitmap = CreateCompatibleBitmap(screen, size, size);
	ReleaseDC(NULL, screen);
	if (!bitmap)
	{
		DeleteDC(dc);
		return NULL;
	}

	HGDIOBJ old = SelectObject(dc, bitmap);
	RECT all = { 0, 0, size, size };
	FillRect(dc, &all, GetSysColorBrush(COLOR_3DFACE));

	// Flag on top, language code below (like the drive buttons)
	const Language lang = GetLanguage();
	const int flagWidth = size * 3 / 4;
	const int flagHeight = flagWidth * 2 / 3;
	DrawFlagInset(dc, (size - flagWidth) / 2, 3, flagWidth, flagHeight, lang);

	HFONT font = CreateFontW(-(size / 4), 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
		OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, DEFAULT_QUALITY, DEFAULT_PITCH | FF_SWISS, L"Arial");
	HGDIOBJ oldFont = SelectObject(dc, font);
	SetBkMode(dc, TRANSPARENT);
	SetTextColor(dc, GetSysColor(COLOR_BTNTEXT));
	RECT text = { 0, 3 + flagHeight + 1, size, size };
	DrawTextW(dc, g_languageCodes[lang], -1, &text, DT_CENTER | DT_SINGLELINE | DT_NOPREFIX);
	SelectObject(dc, oldFont);
	DeleteObject(font);

	SelectObject(dc, old);
	DeleteDC(dc);
	return bitmap;
}

bool ShowLanguageMenu(HWND owner, int x, int y)
{
	HMENU menu = CreatePopupMenu();
	if (!menu)
		return false;

	HBITMAP flags[LANG_NUM] = {0};
	const int height = GetSystemMetrics(SM_CYMENUCHECK) > 16 ? GetSystemMetrics(SM_CYMENUCHECK) : 16;
	const int width = height * 3 / 2;

	for (int i = 0; i < LANG_NUM; i++)
	{
		flags[i] = CreateFlagBitmap(width, height, (Language)i);

		MENUITEMINFOW item = {0};
		item.cbSize = sizeof(item);
		item.fMask = MIIM_ID | MIIM_STRING | MIIM_BITMAP | MIIM_STATE;
		item.wID = 1 + i;
		item.dwTypeData = (LPWSTR)g_languageNames[i];
		item.hbmpItem = flags[i];
		item.fState = (i == GetLanguage()) ? (MFS_CHECKED | MFS_DEFAULT) : MFS_ENABLED;
		InsertMenuItemW(menu, i, TRUE, &item);
	}

	SetForegroundWindow(owner);
	const int chosen = TrackPopupMenu(menu, TPM_RIGHTALIGN | TPM_TOPALIGN | TPM_RETURNCMD | TPM_NONOTIFY | TPM_LEFTBUTTON,
		x, y, 0, owner, NULL);
	DestroyMenu(menu);

	for (int i = 0; i < LANG_NUM; i++)
	{
		if (flags[i])
			DeleteObject(flags[i]);
	}

	if (chosen < 1 || chosen > LANG_NUM || chosen - 1 == GetLanguage())
		return false;

	SetLanguage((Language)(chosen - 1));
	return true;
}

UINT GetLanguageChangedMessage(void)
{
	return g_msgLanguageChanged;
}

//===========================================================================
// Automatic translation of AppleWin's dialogs

static bool IsOurDialog(HWND hwnd)
{
	return GetClass(hwnd) == L"#32770" && (HINSTANCE)GetWindowLongPtrW(hwnd, GWLP_HINSTANCE) == g_hInstance;
}

static HWND FindTabControl(HWND hwnd)
{
	return FindWindowExW(hwnd, NULL, WC_TABCONTROLW, NULL);
}

static bool IsPropertySheet(HWND hwnd)
{
	return hwnd && GetClass(hwnd) == L"#32770" && FindTabControl(hwnd) != NULL;
}

static void OnDialogInit(HWND hwnd)
{
	if (!IsOurDialog(hwnd))
		return;

	TranslateWindow(hwnd);

	// A property page: also translate its sheet (title, tabs, buttons)
	HWND parent = GetParent(hwnd);
	if (IsPropertySheet(parent) && !IsOurDialog(parent))
		TranslateWindow(parent);
}

// Translates the dialog right after its WM_INITDIALOG, then removes itself
static LRESULT CALLBACK InitDialogSubclass(HWND hwnd, UINT message, WPARAM wparam, LPARAM lparam, UINT_PTR id, DWORD_PTR)
{
	if (message == WM_INITDIALOG)
	{
		const LRESULT res = DefSubclassProc(hwnd, message, wparam, lparam);
		RemoveWindowSubclass(hwnd, InitDialogSubclass, id);
		OnDialogInit(hwnd);
		return res;
	}
	if (message == WM_NCDESTROY)
		RemoveWindowSubclass(hwnd, InitDialogSubclass, id);
	return DefSubclassProc(hwnd, message, wparam, lparam);
}

// Called only when a window is created (not for every message, which made
// the Windows file dialogs slow): our dialogs get the subclass above
static LRESULT CALLBACK HookProc(int code, WPARAM wparam, LPARAM lparam)
{
	if (code == HCBT_CREATEWND)
	{
		const CBT_CREATEWNDW* create = (const CBT_CREATEWNDW*)lparam;
		if (create->lpcs->hInstance == g_hInstance && (LPCWSTR)create->lpcs->lpszClass == MAKEINTRESOURCEW(32770))
			SetWindowSubclass((HWND)wparam, InitDialogSubclass, 1, 0);
	}
	return CallNextHookEx(g_hook, code, wparam, lparam);
}

static BOOL CALLBACK RetranslateProc(HWND hwnd, LPARAM)
{
	if (GetClass(hwnd) != L"#32770")
		return TRUE;

	const bool sheet = IsPropertySheet(hwnd);
	if (!IsOurDialog(hwnd) && !sheet)
		return TRUE;	// message boxes, file dialogs...

	TranslateWindow(hwnd);

	SendMessageW(hwnd, g_msgLanguageChanged, 0, 0);
	if (sheet)
	{
		// the pages are children of the sheet
		for (HWND page = FindWindowExW(hwnd, NULL, L"#32770", NULL); page; page = FindWindowExW(hwnd, page, L"#32770", NULL))
			SendMessageW(page, g_msgLanguageChanged, 0, 0);
	}

	RedrawWindow(hwnd, NULL, NULL, RDW_INVALIDATE | RDW_ALLCHILDREN | RDW_ERASE);
	return TRUE;
}

void SetLanguage(Language lang)
{
	if (lang < LANG_EN || lang >= LANG_NUM || lang == GetLanguage())
		return;

	SetCurrentLanguage(lang);
	RegSaveString(REG_CONFIG, REGVALUE_LANGUAGE, true, std::to_string((int)lang));

	EnumThreadWindows(GetCurrentThreadId(), RetranslateProc, 0);
}

static Language GetWindowsLanguage(void)
{
	switch (PRIMARYLANGID(GetUserDefaultUILanguage()))
	{
	case LANG_PORTUGUESE:	return LANG_PT;
	case LANG_ITALIAN:		return LANG_IT;
	case LANG_SPANISH:		return LANG_ES;
	case LANG_FRENCH:		return LANG_FR;
	case LANG_GERMAN:		return LANG_DE;
	case LANG_DUTCH:		return LANG_NL;
	case LANG_RUSSIAN:		return LANG_RU;
	case LANG_POLISH:		return LANG_PL;
	default:				return LANG_EN;
	}
}

void Initialize(HINSTANCE hInstance)
{
	if (g_hook)
		return;

	g_hInstance = hInstance;
	g_msgLanguageChanged = RegisterWindowMessageW(L"AppleWin.LanguageChanged");

	uint32_t value = 0;
	if (RegLoadValue(REG_CONFIG, REGVALUE_LANGUAGE, true, &value) && value < LANG_NUM)
		SetCurrentLanguage((Language)value);
	else
		SetCurrentLanguage(GetWindowsLanguage());

	g_hook = SetWindowsHookExW(WH_CBT, HookProc, NULL, GetCurrentThreadId());
}

void Uninitialize(void)
{
	if (g_hook)
		UnhookWindowsHookEx(g_hook);
	g_hook = NULL;
}

}
