#pragma once

// Joystick button mapping: which PC controller buttons press the Apple buttons and keys,
// what the direction pad (POV hat) does, and the analog dead zone.
// Buttons are numbered as in Windows' "Game Controllers" panel (joy.cpl): 1..32.
// Each action takes a list ("1,3"); an empty list switches the action off.

#include <string>

enum JOYMAP_ACTION { JM_BUTTON0 = 0, JM_BUTTON1, JM_SPACE, JM_RETURN, JM_ESCAPE, JM_NUM };
enum JOYMAP_POV { JM_POV_STICK = 0, JM_POV_ARROWS, JM_POV_IGNORE, JM_POV_NUM };
enum JOYMAP_POV_DIRECTION { JM_POV_DIR_UP = 1, JM_POV_DIR_RIGHT = 2, JM_POV_DIR_DOWN = 4, JM_POV_DIR_LEFT = 8 };
enum JOYMAP_PROFILE { JM_PROFILE_DEFAULT = 0, JM_PROFILE_TWINSHOCK, JM_PROFILE_PLAYSTATION, JM_PROFILE_CUSTOM, JM_PROFILE_NUM };

const UINT kJoyMapMaxDeadZone = 90;	// percent

struct JoyMapSettings
{
	JoyMapSettings();	// AppleWin's own behaviour: buttons 1 and 2, no dead zone

	void SetProfile(UINT profile);
	UINT MatchingProfile() const;	// JM_PROFILE_CUSTOM if the buttons match no profile

	std::string buttons[JM_NUM];
	UINT povMode;
	UINT deadZone;	// percent
};

void		JoyMapLoad(UINT joyNum, JoyMapSettings& settings);
void		JoyMapSave(UINT joyNum, const JoyMapSettings& settings);
uint32_t	JoyMapParseButtons(const std::string& text);	// "1,3" -> bits 0 and 2; invalid entries are ignored
std::string	JoyMapButtonsToText(uint32_t mask);
UINT		JoyMapPovDirections(DWORD pov);	// JM_POV_DIR_* bits; diagonals press two directions

void		JoyMapShowDialog(HWND parent, UINT joyNum);
