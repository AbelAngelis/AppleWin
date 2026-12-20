/*
AppleWin : An Apple //e emulator for Windows

Copyright (C) 1994-1996, Michael O'Brien
Copyright (C) 1999-2001, Oliver Schmidt
Copyright (C) 2002-2005, Tom Charlesworth
Copyright (C) 2006-2007, Tom Charlesworth, Michael Pohoreski, Nick Westgate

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

/* Description: Parallel Printer Interface Card emulation
 *
 * Author: Nick Westgate, Stannev
 */

#include "StdAfx.h"

#include "ParallelPrinter.h"
#include "Core.h"
#include "Memory.h"
#include "Pravets.h"
#include "Registry.h"
#include "YamlHelper.h"
#include "Interface.h"
#include "Printer/PrintSettings.h"
#include "Printer/PrinterDialogs.h"

#include "../resource/resource.h"

//===========================================================================

void ParallelPrinterCard::InitializeIO(LPBYTE pCxRomPeripheral)
{
	const uint32_t PRINTDRVR_SIZE = APPLE_SLOT_SIZE;
	BYTE* pData = GetFrame().GetResource(IDR_PRINTDRVR_FW, "FIRMWARE", PRINTDRVR_SIZE);
	if(pData == NULL)
		return;

	memcpy(pCxRomPeripheral + m_slot*APPLE_SLOT_SIZE, pData, PRINTDRVR_SIZE);

	RegisterIoHandler(m_slot, IORead, IOWrite, NULL, NULL, this, NULL);
}

//===========================================================================
// Print jobs
//
// Every byte the Apple II sends is collected in m_jobData. When the program stops
// sending data for the configured idle time, the job is handed to the Epson
// emulation, which renders it and produces the PDF/PRN/TXT files and/or sends it
// to the Windows printer in a background thread (source/Printer/*).

void ParallelPrinterCard::StartJob()
{
	m_inactivity = 0;
	if (!m_jobActive)
	{
		m_jobActive = true;
		m_jobData.clear();
		m_jobData.reserve(64 * 1024);
	}
}

void ParallelPrinterCard::EndJob()
{
	m_inactivity = 0;
	if (!m_jobActive)
		return;
	m_jobActive = false;

	if (m_jobData.empty())
		return;

	const Printer::PrintSettings& settings = Printer::GetPrintSettings();
	Printer::PrintJob* job = new Printer::PrintJob;
	job->data.swap(m_jobData);
	job->programName = Printer::GetCurrentProgramName();
	GetLocalTime(&job->time);
	job->settings = settings;
	job->paper = settings.EffectivePaper();
	job->style = settings.EffectiveStyle();
	job->typedName = settings.typedName;
	job->ownerWindow = GetFrame().g_hFrameWindow;
	m_jobData.clear();

	Printer::OnJobFinished(job);
}

UINT ParallelPrinterCard::GetIdleLimit()
{
	return Printer::GetPrintSettings().idleSeconds;
}

//===========================================================================
void ParallelPrinterCard::Destroy()
{
	EndJob();
	Printer::SpoolerShutdown();	// wait for jobs being written/printed
}

//===========================================================================
void ParallelPrinterCard::Update(const ULONG nExecutedCycles)
{
	if (!m_jobActive)
		return;

	// The idle time is counted in emulated seconds. While the last line is still open
	// (no CR, LF or FF after the last data, e.g. Print Shop computing the next part of a
	// graphics page), the program is in the middle of the page: wait at least 5 minutes,
	// so the page is not split into two jobs.
	const UINT kOpenLineSeconds = 300;
	UINT seconds = GetIdleLimit();
	if (IsLineOpen() && seconds < kOpenLineSeconds)
		seconds = kOpenLineSeconds;
	double limit = seconds * g_fCurrentCLK6502;
	if (limit > 4.0e9)
		limit = 4.0e9;	// m_inactivity is 32-bit

	if (m_inactivity < limit)
		m_inactivity += nExecutedCycles;

	if (m_inactivity >= limit)
	{
		// inactive: the job is complete
		EndJob();
	}
}

//===========================================================================
// True when more than a short command came after the last CR, LF or FF: a program
// that ends a job with a short command (ESC @, ESC A n...) is not in the middle of a line
bool ParallelPrinterCard::IsLineOpen() const
{
	const size_t kShortCommand = 8;
	const size_t size = m_jobData.size();
	if (size <= kShortCommand)
		return false;
	for (size_t i = size - kShortCommand - 1; i < size; i++)
	{
		const BYTE c = m_jobData[i] & 0x7F;
		if (c == 0x0D || c == 0x0A || c == 0x0C)
			return false;
	}
	return true;
}

//===========================================================================
void ParallelPrinterCard::Reset(const bool powerCycle)
{
	EndJob();
}

//===========================================================================
BYTE __stdcall ParallelPrinterCard::IORead(WORD, WORD address, BYTE, BYTE, ULONG)
{
	UINT slot = ((address & 0xff) >> 4) - 8;
	ParallelPrinterCard* card = (ParallelPrinterCard*)MemGetSlotParameters(slot);

	// Status poll: keeps an active job alive, but does not start one
	if (card->m_jobActive)
		card->m_inactivity = 0;
	return 0xFF; // status - TODO?
}

//===========================================================================
BYTE __stdcall ParallelPrinterCard::IOWrite(WORD, WORD address, BYTE, BYTE value, ULONG)
{
	UINT slot = ((address & 0xff) >> 4) - 8;
	ParallelPrinterCard* card = (ParallelPrinterCard*)MemGetSlotParameters(slot);

	// only allow writes to the load output port (i.e., $C090)
	if ((address & 0xF) != 0)
		return 0;

	card->StartJob();

	// The raw byte is kept (bit 7 included): the Epson emulation decides how to use it
	BYTE c = value;

	if (IsPravets(GetApple2Type()))
	{
		if (Printer::GetPrintSettings().convertEncoding)
			c = GetPravets().ConvertToPrinterChar(value);
	}

	card->m_jobData.push_back(c);
	return 0;
}

//===========================================================================

const std::string& ParallelPrinterCard::GetFilename()
{
	return m_szPrintFilename;
}

#define DEFAULT_PRINT_FILENAME "Printer.txt"

void ParallelPrinterCard::SetFilename(const std::string& prtFilename)
{
	if (!prtFilename.empty())
	{
		m_szPrintFilename = prtFilename;
	}
	else  //No registry entry is available
	{
		m_szPrintFilename = g_sProgramDir + DEFAULT_PRINT_FILENAME;
		RegSaveString(REG_CONFIG, REGVALUE_PRINTER_FILENAME, true, m_szPrintFilename);
	}
}

//===========================================================================

void ParallelPrinterCard::GetRegistryConfig()
{
	std::string regSection = RegGetConfigSlotSection(m_slot);

	uint32_t dwTmp;
	char szFilename[MAX_PATH];

	if (RegLoadValue(regSection.c_str(), REGVALUE_DUMP_TO_PRINTER, true, &dwTmp))
		SetDumpToPrinter(dwTmp != 0);

	if (RegLoadValue(regSection.c_str(), REGVALUE_CONVERT_ENCODING, true, &dwTmp))
	{
		SetConvertEncoding(dwTmp != 0);
		// The option now lives in the printer settings (.ini): take the old value once
		Printer::PrintSettings& settings = Printer::GetPrintSettings();
		if (!settings.convertEncodingInIni)
			settings.convertEncoding = (dwTmp != 0);
	}

	if (RegLoadValue(regSection.c_str(), REGVALUE_FILTER_UNPRINTABLE, true, &dwTmp))
		SetFilterUnprintable(dwTmp != 0);

	if (RegLoadValue(regSection.c_str(), REGVALUE_PRINTER_APPEND, true, &dwTmp))
		SetPrinterAppend(dwTmp != 0);

	if (RegLoadString(regSection.c_str(), REGVALUE_PRINTER_FILENAME, true, szFilename, MAX_PATH, ""))
		SetFilename(szFilename);

	if (RegLoadValue(regSection.c_str(), REGVALUE_PRINTER_IDLE_LIMIT, true, &dwTmp))
		SetIdleLimit(dwTmp);	// legacy, the idle time now comes from the printer settings (.ini)
}

void ParallelPrinterCard::SetRegistryConfig()
{
	std::string regSection = RegGetConfigSlotSection(m_slot);
	RegSaveValue(regSection.c_str(), REGVALUE_DUMP_TO_PRINTER, true, GetDumpToPrinter());
	RegSaveValue(regSection.c_str(), REGVALUE_CONVERT_ENCODING, true, GetConvertEncoding());
	RegSaveValue(regSection.c_str(), REGVALUE_FILTER_UNPRINTABLE, true, GetFilterUnprintable());
	RegSaveValue(regSection.c_str(), REGVALUE_PRINTER_APPEND, true, GetPrinterAppend());
	RegSaveString(regSection.c_str(), REGVALUE_PRINTER_FILENAME, true, GetFilename());
	RegSaveValue(regSection.c_str(), REGVALUE_PRINTER_IDLE_LIMIT, true, GetIdleLimit());
}

//===========================================================================

#define SS_YAML_KEY_INACTIVITY "Inactivity"
#define SS_YAML_KEY_IDLELIMIT "Printer Idle Limit"
#define SS_YAML_KEY_FILENAME "Print Filename"
#define SS_YAML_KEY_FILEOPEN "Is File Open"
#define SS_YAML_KEY_DUMPTOPRINTER "Dump To Printer"
#define SS_YAML_KEY_CONVERTENCODING "Convert Encoding"
#define SS_YAML_KEY_FILTERUNPRINTABLE "Filter Unprintable"
#define SS_YAML_KEY_APPEND "Printer Append"
#define SS_YAML_KEY_DUMPTOREALPRINTER "Enable Dump To Real Printer"

const std::string& ParallelPrinterCard::GetSnapshotCardName()
{
	static const std::string name("Generic Printer");
	return name;
}

void ParallelPrinterCard::SaveSnapshot(class YamlSaveHelper& yamlSaveHelper)
{
	YamlSaveHelper::Slot slot(yamlSaveHelper, ParallelPrinterCard::GetSnapshotCardName(), m_slot, 1);

	YamlSaveHelper::Label state(yamlSaveHelper, "%s:\n", SS_YAML_KEY_STATE);
	yamlSaveHelper.SaveUint(SS_YAML_KEY_INACTIVITY, m_inactivity);
	yamlSaveHelper.SaveUint(SS_YAML_KEY_IDLELIMIT, m_printerIdleLimit);
	yamlSaveHelper.SaveString(SS_YAML_KEY_FILENAME, m_szPrintFilename);
	yamlSaveHelper.SaveBool(SS_YAML_KEY_FILEOPEN, false);	// a job in progress is not saved
	yamlSaveHelper.SaveBool(SS_YAML_KEY_DUMPTOPRINTER, m_bDumpToPrinter);
	yamlSaveHelper.SaveBool(SS_YAML_KEY_CONVERTENCODING, m_bConvertEncoding);
	yamlSaveHelper.SaveBool(SS_YAML_KEY_FILTERUNPRINTABLE, m_bFilterUnprintable);
	yamlSaveHelper.SaveBool(SS_YAML_KEY_APPEND, m_bPrinterAppend);
	yamlSaveHelper.SaveBool(SS_YAML_KEY_DUMPTOREALPRINTER, m_bEnableDumpToRealPrinter);
}

bool ParallelPrinterCard::LoadSnapshot(class YamlLoadHelper& yamlLoadHelper, UINT version)
{
	if (version != 1)
		Card::ThrowErrorInvalidVersion(CT_GenericPrinter, version);

	m_inactivity				= yamlLoadHelper.LoadUint(SS_YAML_KEY_INACTIVITY);
	m_printerIdleLimit			= yamlLoadHelper.LoadUint(SS_YAML_KEY_IDLELIMIT);
	m_szPrintFilename = yamlLoadHelper.LoadString(SS_YAML_KEY_FILENAME);

	yamlLoadHelper.LoadBool(SS_YAML_KEY_FILEOPEN);	// a job in progress is not restored
	m_bPrinterAppend = yamlLoadHelper.LoadBool(SS_YAML_KEY_APPEND);
	m_jobActive = false;
	m_jobData.clear();

	m_bDumpToPrinter			= yamlLoadHelper.LoadBool(SS_YAML_KEY_DUMPTOPRINTER);
	m_bConvertEncoding			= yamlLoadHelper.LoadBool(SS_YAML_KEY_CONVERTENCODING);
	m_bFilterUnprintable		= yamlLoadHelper.LoadBool(SS_YAML_KEY_FILTERUNPRINTABLE);
	m_bEnableDumpToRealPrinter	= yamlLoadHelper.LoadBool(SS_YAML_KEY_DUMPTOREALPRINTER);

	return true;
}
