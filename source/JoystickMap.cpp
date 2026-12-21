/*
AppleWin : An Apple //e emulator for Windows

Joystick button mapping (see JoystickMap.h) and its dialog:
. which PC controller buttons press Apple button 0/1 and the Space, Return and Esc keys
. what the direction pad (POV hat) does, and the dead zone of the analog stick
. "Live" mirror of the controller, and "Detect" to capture a button

Saved in the registry, one section per Apple joystick ("Joystick 1 Mapping", "Joystick 2 Mapping").
*/

#include "StdAfx.h"

#include "JoystickMap.h"
#include "Joystick.h"
#include "Registry.h"
#include "Interface.h"
#include "Language/Language.h"
#include "../resource/resource.h"

//===========================================================================
// Settings

static const char* const kSectionName[JN_NUM] = { "Joystick 1 Mapping", "Joystick 2 Mapping" };
static const char* const kActionKey[JM_NUM] = { "Button 0", "Button 1", "Space", "Return", "Escape" };
static const char kNone[] = "none";	// an action switched off (an empty value would read back as "missing")

// Factory maps. Numbers as joy.cpl shows them; "Twin Shock" was measured on that controller.
static const char* const kProfileButtons[JM_PROFILE_CUSTOM][JM_NUM] =
{
	{ "1",   "2",   "", "",   ""  },	// AppleWin: what it always did
	{ "3",   "4",   "", "",   ""  },	// Twin Shock
	{ "1,3", "2,4", "", "10", "9" },	// PlayStation: Start = Return, Select = Esc
};

JoyMapSettings::JoyMapSettings()
	: povMode(JM_POV_STICK)
	, deadZone(0)
{
	SetProfile(JM_PROFILE_DEFAULT);
}

void JoyMapSettings::SetProfile(UINT profile)
{
	if (profile >= JM_PROFILE_CUSTOM)
		return;
	for (UINT a = 0; a < JM_NUM; a++)
		buttons[a] = kProfileButtons[profile][a];
}

UINT JoyMapSettings::MatchingProfile() const
{
	for (UINT p = 0; p < JM_PROFILE_CUSTOM; p++)
	{
		bool same = true;
		for (UINT a = 0; a < JM_NUM && same; a++)
			same = JoyMapParseButtons(buttons[a]) == JoyMapParseButtons(kProfileButtons[p][a]);
		if (same)
			return p;
	}
	return JM_PROFILE_CUSTOM;
}

uint32_t JoyMapParseButtons(const std::string& text)
{
	uint32_t mask = 0;
	size_t i = 0;
	while (i < text.size())
	{
		const size_t end = text.find_first_of(",; ", i);
		const std::string token = text.substr(i, end == std::string::npos ? std::string::npos : end - i);
		i = (end == std::string::npos) ? text.size() : end + 1;

		if (token.empty() || token.size() > 2 || token.find_first_not_of("0123456789") != std::string::npos)
			continue;	// invalid entries are ignored
		const int number = atoi(token.c_str());
		if (number >= 1 && number <= 32)
			mask |= 1u << (number - 1);
	}
	return mask;
}

std::string JoyMapButtonsToText(uint32_t mask)
{
	std::string text;
	for (int b = 0; b < 32; b++)
	{
		if (!(mask & (1u << b)))
			continue;
		if (!text.empty())
			text += ",";
		text += std::to_string(b + 1);
	}
	return text;
}

UINT JoyMapPovDirections(DWORD pov)
{
	if (pov >= 36000)	// JOY_POVCENTERED = 0xFFFF
		return 0;

	// Each direction takes 135 degrees, so that diagonals press two directions
	UINT directions = 0;
	if (pov >= 29250 || pov <= 6750)  directions |= JM_POV_DIR_UP;
	if (pov >= 2250 && pov <= 15750)  directions |= JM_POV_DIR_RIGHT;
	if (pov >= 11250 && pov <= 24750) directions |= JM_POV_DIR_DOWN;
	if (pov >= 20250 && pov <= 33750) directions |= JM_POV_DIR_LEFT;
	return directions;
}

void JoyMapLoad(UINT joyNum, JoyMapSettings& settings)
{
	settings = JoyMapSettings();
	if (joyNum >= JN_NUM)
		return;

	for (UINT a = 0; a < JM_NUM; a++)
	{
		char buffer[64] = { 0 };
		if (RegLoadString(kSectionName[joyNum], kActionKey[a], true, buffer, sizeof(buffer)))
			settings.buttons[a] = JoyMapButtonsToText(JoyMapParseButtons(buffer));	// "none" -> ""
	}

	uint32_t value = 0;
	if (RegLoadValue(kSectionName[joyNum], "Direction pad", true, &value) && value < JM_POV_NUM)
		settings.povMode = value;
	if (RegLoadValue(kSectionName[joyNum], "Dead zone", true, &value) && value <= kJoyMapMaxDeadZone)
		settings.deadZone = value;
}

void JoyMapSave(UINT joyNum, const JoyMapSettings& settings)
{
	if (joyNum >= JN_NUM)
		return;

	for (UINT a = 0; a < JM_NUM; a++)
	{
		const std::string text = JoyMapButtonsToText(JoyMapParseButtons(settings.buttons[a]));
		RegSaveString(kSectionName[joyNum], kActionKey[a], true, text.empty() ? kNone : text);
	}
	RegSaveValue(kSectionName[joyNum], "Direction pad", true, (uint32_t)settings.povMode);
	RegSaveValue(kSectionName[joyNum], "Dead zone", true, (uint32_t)settings.deadZone);
}

//===========================================================================
// Dialog

namespace
{
	const UINT_PTR kLiveTimer = 1;
	const UINT kLiveMs = 40;			// 25 times a second
	const DWORD kDetectTimeoutMs = 10000;

	struct DialogState
	{
		UINT joyNum;
		JoyMapSettings settings;
		int detectRow;					// -1: not detecting
		bool detectWaitRelease;			// first all buttons must be up, so a held button is not captured
		DWORD detectStart;
		bool filling;					// setting the fields: no "Custom" profile switch
	};

	int Device(UINT joyNum)
	{
		return (joyNum == JN_JOYSTICK0) ? GetJoystick1() : GetJoystick2();
	}

	std::wstring ReplaceNumber(std::wstring text, int number)
	{
		const size_t pos = text.find(L"%d");
		if (pos != std::wstring::npos)
			text.replace(pos, 2, std::to_wstring(number));
		return text;
	}

	std::wstring GetItemTextW(HWND hDlg, int id)
	{
		wchar_t buffer[256] = { 0 };
		GetDlgItemTextW(hDlg, id, buffer, 256);
		return buffer;
	}

	std::string GetItemTextA(HWND hDlg, int id)
	{
		char buffer[256] = { 0 };
		GetDlgItemTextA(hDlg, id, buffer, sizeof(buffer));
		return buffer;
	}

	void ShowDeviceName(HWND hDlg, DialogState& state)
	{
		JOYCAPSA caps;
		const int device = Device(state.joyNum);
		std::wstring name;
		if (device >= 0 && joyGetDevCapsA(device, &caps, sizeof(caps)) == JOYERR_NOERROR)
			name = Lang::Utf8ToWide(Lang::AcpToUtf8(caps.szPname));
		else
			name = Lang::TextW("joymap.nodevice");
		SetDlgItemTextW(hDlg, IDC_JOYMAP_NAME, name.c_str());
	}

	void FillButtons(HWND hDlg, DialogState& state)
	{
		state.filling = true;
		for (UINT a = 0; a < JM_NUM; a++)
			SetDlgItemTextA(hDlg, IDC_JOYMAP_EDIT0 + a, state.settings.buttons[a].c_str());
		SendDlgItemMessage(hDlg, IDC_JOYMAP_PROFILE, CB_SETCURSEL, state.settings.MatchingProfile(), 0);
		state.filling = false;
	}

	void FillAll(HWND hDlg, DialogState& state)
	{
		FillButtons(hDlg, state);
		CheckRadioButton(hDlg, IDC_JOYMAP_POV0, IDC_JOYMAP_POV0 + JM_POV_NUM - 1, IDC_JOYMAP_POV0 + state.settings.povMode);
		SetDlgItemInt(hDlg, IDC_JOYMAP_DEADZONE, state.settings.deadZone, FALSE);
	}

	void ReadButtons(HWND hDlg, DialogState& state)
	{
		for (UINT a = 0; a < JM_NUM; a++)
			state.settings.buttons[a] = GetItemTextA(hDlg, IDC_JOYMAP_EDIT0 + a);
	}

	void StopDetect(DialogState& state)
	{
		state.detectRow = -1;
	}

	void StartDetect(HWND hDlg, DialogState& state, int row)
	{
		state.detectRow = row;
		state.detectWaitRelease = true;
		state.detectStart = GetTickCount();
		SetFocus(GetDlgItem(hDlg, IDC_JOYMAP_EDIT0 + row));
	}

	// Live mirror of the controller, and "Detect"
	void UpdateLive(HWND hDlg, DialogState& state)
	{
		const int device = Device(state.joyNum);
		JOYCAPS caps;
		JOYINFOEX info;
		memset(&info, 0, sizeof(info));
		info.dwSize = sizeof(info);
		info.dwFlags = JOY_RETURNALL | JOY_RETURNPOVCTS;
		if (device < 0 || joyGetDevCaps(device, &caps, sizeof(caps)) != JOYERR_NOERROR || joyGetPosEx(device, &info) != JOYERR_NOERROR)
		{
			StopDetect(state);
			SetDlgItemTextW(hDlg, IDC_JOYMAP_LIVE, Lang::TextW("joymap.nodevice").c_str());
			return;
		}

		if (state.detectRow >= 0)
		{
			if (GetTickCount() - state.detectStart > kDetectTimeoutMs)
			{
				StopDetect(state);
			}
			else if (state.detectWaitRelease)
			{
				if (info.dwButtons == 0)
					state.detectWaitRelease = false;
			}
			else if (info.dwButtons != 0)
			{
				// The first button pressed
				int button = 0;
				while (!(info.dwButtons & (1u << button)))
					button++;
				SetDlgItemTextA(hDlg, IDC_JOYMAP_EDIT0 + state.detectRow, std::to_string(button + 1).c_str());
				StopDetect(state);
			}
		}

		std::wstring text;
		if (state.detectRow >= 0)
		{
			const std::wstring label = GetItemTextW(hDlg, IDC_JOYMAP_LABEL0 + state.detectRow);
			text = state.detectWaitRelease ? Lang::TextW("joymap.detect.release")
			                               : Lang::TextW("joymap.detect.press") + L" " + label;
		}
		else
		{
			// Stick: an arrow once it is past a quarter of its travel
			std::wstring stick;
			const DWORD xRange = caps.wXmax - caps.wXmin, yRange = caps.wYmax - caps.wYmin;
			const DWORD x = info.dwXpos - caps.wXmin, y = info.dwYpos - caps.wYmin;
			if (xRange && x < xRange / 4)     stick += L"\x2190";
			if (yRange && y < yRange / 4)     stick += L"\x2191";
			if (xRange && x > xRange * 3 / 4) stick += L"\x2192";
			if (yRange && y > yRange * 3 / 4) stick += L"\x2193";
			if (stick.empty())
				stick = L"\x00B7";

			std::wstring pad;
			const UINT directions = (caps.wCaps & JOYCAPS_HASPOV) ? JoyMapPovDirections(info.dwPOV) : 0;
			if (directions & JM_POV_DIR_LEFT)  pad += L"\x2190";
			if (directions & JM_POV_DIR_UP)    pad += L"\x2191";
			if (directions & JM_POV_DIR_RIGHT) pad += L"\x2192";
			if (directions & JM_POV_DIR_DOWN)  pad += L"\x2193";
			if (pad.empty())
				pad = L"\x00B7";

			std::wstring buttons;
			for (int b = 0; b < 32; b++)
				if (info.dwButtons & (1u << b))
					buttons += L" " + std::to_wstring(b + 1);
			if (buttons.empty())
				buttons = L" \x00B7";

			text = Lang::TextW("joymap.live.stick") + L" " + stick + L"    " +
			       Lang::TextW("joymap.live.pad") + L" " + pad + L"    " +
			       Lang::TextW("joymap.live.buttons") + buttons;
		}

		if (GetItemTextW(hDlg, IDC_JOYMAP_LIVE) != text)	// no flicker
			SetDlgItemTextW(hDlg, IDC_JOYMAP_LIVE, text.c_str());
	}

	INT_PTR CALLBACK JoyMapDlgProc(HWND hDlg, UINT message, WPARAM wparam, LPARAM lparam)
	{
		DialogState* state = (DialogState*)GetWindowLongPtr(hDlg, GWLP_USERDATA);

		switch (message)
		{
		case WM_INITDIALOG:
			{
				state = (DialogState*)lparam;
				SetWindowLongPtr(hDlg, GWLP_USERDATA, (LONG_PTR)state);
				JoyMapSetDialogOpen(true);	// while mapping, the buttons send no keys to the Apple

				SetWindowTextW(hDlg, ReplaceNumber(Lang::TextW("joymap.title"), state->joyNum + 1).c_str());

				HWND profile = GetDlgItem(hDlg, IDC_JOYMAP_PROFILE);
				SendMessageW(profile, CB_ADDSTRING, 0, (LPARAM)Lang::TextW("joymap.profile.default").c_str());
				SendMessageW(profile, CB_ADDSTRING, 0, (LPARAM)L"Twin Shock");
				SendMessageW(profile, CB_ADDSTRING, 0, (LPARAM)L"PlayStation");
				SendMessageW(profile, CB_ADDSTRING, 0, (LPARAM)Lang::TextW("joymap.profile.custom").c_str());
				Lang::FitComboDropWidth(profile);

				for (UINT a = 0; a < JM_NUM; a++)
					SendDlgItemMessage(hDlg, IDC_JOYMAP_EDIT0 + a, EM_LIMITTEXT, 40, 0);
				SendDlgItemMessage(hDlg, IDC_JOYMAP_DEADZONE, EM_LIMITTEXT, 2, 0);

				if (state->joyNum == JN_JOYSTICK1)
				{
					// The 2nd Apple joystick has one button (Apple buttons 1 and 2)
					SetDlgItemTextW(hDlg, IDC_JOYMAP_LABEL0, Lang::TextW("joymap.label.fire").c_str());
					EnableWindow(GetDlgItem(hDlg, IDC_JOYMAP_LABEL0 + JM_BUTTON1), FALSE);
					EnableWindow(GetDlgItem(hDlg, IDC_JOYMAP_EDIT0 + JM_BUTTON1), FALSE);
					EnableWindow(GetDlgItem(hDlg, IDC_JOYMAP_DETECT0 + JM_BUTTON1), FALSE);
				}

				FillAll(hDlg, *state);
				ShowDeviceName(hDlg, *state);
				UpdateLive(hDlg, *state);
				SetTimer(hDlg, kLiveTimer, kLiveMs, NULL);
			}
			return TRUE;

		case WM_TIMER:
			if (state && wparam == kLiveTimer)
				UpdateLive(hDlg, *state);
			return TRUE;

		case WM_COMMAND:
			{
				if (!state)
					break;
				const int id = LOWORD(wparam);

				if (id >= IDC_JOYMAP_DETECT0 && id < IDC_JOYMAP_DETECT0 + JM_NUM)
				{
					StartDetect(hDlg, *state, id - IDC_JOYMAP_DETECT0);
					return TRUE;
				}

				if (id >= IDC_JOYMAP_EDIT0 && id < IDC_JOYMAP_EDIT0 + JM_NUM)
				{
					if (HIWORD(wparam) == EN_CHANGE && !state->filling)
					{
						ReadButtons(hDlg, *state);
						SendDlgItemMessage(hDlg, IDC_JOYMAP_PROFILE, CB_SETCURSEL, state->settings.MatchingProfile(), 0);
					}
					return TRUE;
				}

				switch (id)
				{
				case IDC_JOYMAP_PROFILE:
					if (HIWORD(wparam) == CBN_SELCHANGE)
					{
						const UINT profile = (UINT)SendDlgItemMessage(hDlg, IDC_JOYMAP_PROFILE, CB_GETCURSEL, 0, 0);
						if (profile < JM_PROFILE_CUSTOM)
						{
							state->settings.SetProfile(profile);
							FillButtons(hDlg, *state);
						}
					}
					return TRUE;

				case IDC_JOYMAP_RESCAN:
					JoyRescanDevices();
					ShowDeviceName(hDlg, *state);
					return TRUE;

				case IDC_JOYMAP_DEFAULTS:
					StopDetect(*state);
					state->settings = JoyMapSettings();
					FillAll(hDlg, *state);
					return TRUE;

				case IDC_JOYMAP_HELP:
					{
						wchar_t title[128] = { 0 };
						GetWindowTextW(hDlg, title, 128);
						MessageBoxW(hDlg, Lang::TextW("joymap.help").c_str(), title, MB_OK | MB_ICONINFORMATION);
					}
					return TRUE;

				case IDOK:
					{
						ReadButtons(hDlg, *state);
						for (UINT m = 0; m < JM_POV_NUM; m++)
							if (IsDlgButtonChecked(hDlg, IDC_JOYMAP_POV0 + m) == BST_CHECKED)
								state->settings.povMode = m;
						const UINT deadZone = GetDlgItemInt(hDlg, IDC_JOYMAP_DEADZONE, NULL, FALSE);
						state->settings.deadZone = (deadZone > kJoyMapMaxDeadZone) ? kJoyMapMaxDeadZone : deadZone;

						JoyMapSave(state->joyNum, state->settings);
						JoyMapReload();
						EndDialog(hDlg, IDOK);
					}
					return TRUE;

				case IDCANCEL:
					EndDialog(hDlg, IDCANCEL);
					return TRUE;
				}
			}
			break;

		case WM_DESTROY:
			KillTimer(hDlg, kLiveTimer);
			JoyMapSetDialogOpen(false);
			break;
		}

		return FALSE;
	}
}

void JoyMapShowDialog(HWND parent, UINT joyNum)
{
	if (joyNum >= JN_NUM)
		return;

	DialogState state;
	state.joyNum = joyNum;
	JoyMapLoad(joyNum, state.settings);
	state.detectRow = -1;
	state.detectWaitRelease = false;
	state.detectStart = 0;
	state.filling = false;

	DialogBoxParamW(GetFrame().g_hInstance, MAKEINTRESOURCEW(IDD_JOYMAP), parent, JoyMapDlgProc, (LPARAM)&state);
}
