/*
AppleWin : An Apple //e emulator for Windows

Copyright (C) 1994-1996, Michael O'Brien
Copyright (C) 1999-2001, Oliver Schmidt
Copyright (C) 2002-2005, Tom Charlesworth
Copyright (C) 2006-2012, Tom Charlesworth, Michael Pohoreski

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

/* Description: Property Sheet Pages
 *
 * Author: Tom Charlesworth
 *         Spiro Trikaliotis <Spiro.Trikaliotis@gmx.de>
 */

#include "StdAfx.h"

#include "PropertySheet.h"

#include "../Interface.h"
#include "../Windows/AppleWin.h"
#include "../resource/resource.h"

void CPropertySheet::Init()
{
	PROPSHEETPAGEW PropSheetPages[PG_NUM_SHEETS];

	PropSheetPages[PG_CONFIG].dwSize = sizeof(PROPSHEETPAGEW);
	PropSheetPages[PG_CONFIG].dwFlags = PSP_DEFAULT;
	PropSheetPages[PG_CONFIG].hInstance = GetFrame().g_hInstance;
	PropSheetPages[PG_CONFIG].pszTemplate = MAKEINTRESOURCEW(IDD_PROPPAGE_CONFIG);
	PropSheetPages[PG_CONFIG].pfnDlgProc = CPageConfig::DlgProc;

	PropSheetPages[PG_INPUT].dwSize = sizeof(PROPSHEETPAGEW);
	PropSheetPages[PG_INPUT].dwFlags = PSP_DEFAULT;
	PropSheetPages[PG_INPUT].hInstance = GetFrame().g_hInstance;
	PropSheetPages[PG_INPUT].pszTemplate = MAKEINTRESOURCEW(IDD_PROPPAGE_INPUT);
	PropSheetPages[PG_INPUT].pfnDlgProc = CPageInput::DlgProc;

	PropSheetPages[PG_SLOTS].dwSize = sizeof(PROPSHEETPAGEW);
	PropSheetPages[PG_SLOTS].dwFlags = PSP_DEFAULT;
	PropSheetPages[PG_SLOTS].hInstance = GetFrame().g_hInstance;
	PropSheetPages[PG_SLOTS].pszTemplate = MAKEINTRESOURCEW(IDD_PROPPAGE_SLOTS);
	PropSheetPages[PG_SLOTS].pfnDlgProc = CPageSlots::DlgProc;

	PropSheetPages[PG_ADVANCED].dwSize = sizeof(PROPSHEETPAGEW);
	PropSheetPages[PG_ADVANCED].dwFlags = PSP_DEFAULT;
	PropSheetPages[PG_ADVANCED].hInstance = GetFrame().g_hInstance;
	PropSheetPages[PG_ADVANCED].pszTemplate = MAKEINTRESOURCEW(IDD_PROPPAGE_ADVANCED);
	PropSheetPages[PG_ADVANCED].pfnDlgProc = CPageAdvanced::DlgProc;

	PROPSHEETHEADERW PropSheetHeader;

	PropSheetHeader.dwSize = sizeof(PROPSHEETHEADERW);
	PropSheetHeader.dwFlags = PSH_NOAPPLYNOW | /* PSH_NOCONTEXTHELP | */ PSH_PROPSHEETPAGE;
	PropSheetHeader.hwndParent = GetFrame().g_hFrameWindow;
	PropSheetHeader.pszCaption = L"AppleWin Configuration";
	PropSheetHeader.nPages = PG_NUM_SHEETS;
	PropSheetHeader.nStartPage = m_PropertySheetHelper.GetLastPage();
	PropSheetHeader.ppsp = PropSheetPages;

	m_PropertySheetHelper.ResetPageMask();
	m_PropertySheetHelper.SaveCurrentConfig();
	m_PageAdvanced.LoadSaveStateOptions();

	INT_PTR nRes = PropertySheetW(&PropSheetHeader);	// Result: 0=Cancel, 1=OK
}

uint32_t CPropertySheet::GetVolumeMax()
{
	return m_PageConfig.GetVolumeMax();
}

// Called when F11 is pressed
bool CPropertySheet::SaveStateSilent(HWND hWindow)
{
	return m_PropertySheetHelper.SaveStateWithOptions(hWindow, true);
}

// Called when Ctrl+F11/Ctrl+F12 is pressed
bool CPropertySheet::SaveStateSelectImage(HWND hWindow, bool bSave)
{
	if (bSave)
		return m_PropertySheetHelper.SaveStateWithOptions(hWindow, false);	// folder, name and numbering from the Advanced tab

	if(m_PropertySheetHelper.SaveStateSelectImage(hWindow, bSave ? "Select Save State file"
																 : "Select Load State file", bSave,
												  m_PropertySheetHelper.SaveStateFolder()))	// Same folder as Ctrl+F11
	{
		m_PropertySheetHelper.SaveStateUpdate();
		return true;
	}
	else
	{
		return false;	// Cancelled
	}
}

void CPropertySheet::ResetAllToDefault()
{
	m_PageConfig.ResetToDefault();
	m_PageInput.ResetToDefault();
	m_PageSlots.ResetToDefault();
	m_PageAdvanced.ResetToDefault();
}

void CPropertySheet::ApplyConfigAfterClose(UINT bmPages)
{
	if (bmPages & (1 << PG_CONFIG))
		m_PageConfig.ApplyConfigAfterClose();

	if (bmPages & (1 << PG_INPUT))
		m_PageInput.ApplyConfigAfterClose();

	if (bmPages & (1 << PG_SLOTS))
		m_PageSlots.ApplyConfigAfterClose();

	if (bmPages & (1 << PG_ADVANCED))
		m_PageAdvanced.ApplyConfigAfterClose();
	else
		m_PageAdvanced.ApplySaveStateOptions();	// "Reset all to Default" also changes them when the Advanced page was not opened
}
