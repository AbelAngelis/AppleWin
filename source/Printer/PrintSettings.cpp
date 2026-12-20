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

/* Description: Printer output settings, persisted in AppleWin-Impressora.ini
 *
 * Author: Various
 *
 */

#include "StdAfx.h"

#include "PrintSettings.h"

#include "../StrFormat.h"

extern std::string g_sProgramDir;	// Core.h

namespace Printer
{

static const char* const INI_SECTION = "Impressora";
static const char* const INI_FILENAME = "AppleWin-Impressora.ini";

PrintSettings& GetPrintSettings()
{
	static PrintSettings settings;
	static bool loaded = false;
	if (!loaded)
	{
		loaded = true;
		settings.Load();
	}
	return settings;
}

std::string PrintSettings::GetIniPath()
{
	return g_sProgramDir + INI_FILENAME;
}

std::string PrintSettings::GetDefaultFolder()
{
	return g_sProgramDir + "Impressoes";
}

void PrintSettings::SetDefaults()
{
	eightBit = false;
	idleSeconds = 7;

	destination = DEST_FILES;
	askBeforePrint = false;
	showWindowsPrintDialog = true;

	paperMode = CHOICE_FIXED;
	paperDefault = PAPER_LETTER;
	paperLast = PAPER_LETTER;

	styleMode = CHOICE_FIXED;
	styleDefault = STYLE_DOTMATRIX;
	styleLast = STYLE_DOTMATRIX;

	folder = GetDefaultFolder();
	subfolderPerProgram = true;
	formatPDF = true;
	formatPRN = false;
	formatTXT = false;
	pdfPagePerFile = true;
	printerName.clear();
	openFolderAfter = false;

	convertEncoding = false;
	rawToPrinter = false;
	appendSingleFile = false;
	filterUnprintable = true;
	convertEncodingInIni = false;

	nameMode = NAME_APP;
	typedName.clear();
	affixMode = AFFIX_SUFFIX;
	affixDate = true;
	affixText = false;
	affixSeq = false;
	affixTextValue = "";
	seqStart = 1;
	seqDigits = 3;
	separator = "_";
}

//===========================================================================

static int ReadInt(const std::string& ini, const char* key, int def)
{
	return (int)GetPrivateProfileIntA(INI_SECTION, key, def, ini.c_str());
}

static std::string ReadStr(const std::string& ini, const char* key, const std::string& def)
{
	char buf[1024];
	// Values are stored between quotes so that leading/trailing spaces survive
	GetPrivateProfileStringA(INI_SECTION, key, "\x01", buf, sizeof(buf), ini.c_str());
	if (strcmp(buf, "\x01") == 0)
		return def;
	return buf;
}

static void WriteInt(const std::string& ini, const char* key, int value)
{
	WritePrivateProfileStringA(INI_SECTION, key, StrFormat("%d", value).c_str(), ini.c_str());
}

static void WriteStr(const std::string& ini, const char* key, const std::string& value)
{
	// GetPrivateProfileString strips one pair of surrounding quotes
	const std::string quoted = "\"" + value + "\"";
	WritePrivateProfileStringA(INI_SECTION, key, quoted.c_str(), ini.c_str());
}

static int Clamp(int v, int lo, int hi) { return v < lo ? lo : (v > hi ? hi : v); }

void PrintSettings::Load()
{
	SetDefaults();
	const std::string ini = GetIniPath();
	if (GetFileAttributesA(ini.c_str()) == INVALID_FILE_ATTRIBUTES)
		return;

	eightBit = ReadInt(ini, "OitoBits", eightBit) != 0;
	idleSeconds = (UINT)Clamp(ReadInt(ini, "OciosidadeSegundos", idleSeconds), 1, 999);

	destination = Clamp(ReadInt(ini, "Destino", destination), DEST_WINDOWS, DEST_BOTH);
	askBeforePrint = ReadInt(ini, "JanelaAntesDeImprimir", askBeforePrint) != 0;
	showWindowsPrintDialog = ReadInt(ini, "JanelaImpressaoWindows", showWindowsPrintDialog) != 0;

	paperMode = Clamp(ReadInt(ini, "PapelModo", paperMode), CHOICE_FIXED, CHOICE_LAST);
	paperDefault = Clamp(ReadInt(ini, "PapelPadrao", paperDefault), (int)PAPER_LETTER, (int)PAPER_NUM - 1);
	paperLast = Clamp(ReadInt(ini, "PapelUltimo", paperLast), (int)PAPER_LETTER, (int)PAPER_NUM - 1);

	styleMode = Clamp(ReadInt(ini, "EstiloModo", styleMode), CHOICE_FIXED, CHOICE_LAST);
	styleDefault = Clamp(ReadInt(ini, "EstiloPadrao", styleDefault), STYLE_DOTMATRIX, STYLE_WINFONT);
	styleLast = Clamp(ReadInt(ini, "EstiloUltimo", styleLast), STYLE_DOTMATRIX, STYLE_WINFONT);

	folder = ReadStr(ini, "Pasta", folder);
	if (folder.empty()) folder = GetDefaultFolder();
	subfolderPerProgram = ReadInt(ini, "SubpastaPorPrograma", subfolderPerProgram) != 0;
	formatPDF = ReadInt(ini, "FormatoPDF", formatPDF) != 0;
	formatPRN = ReadInt(ini, "FormatoPRN", formatPRN) != 0;
	formatTXT = ReadInt(ini, "FormatoTXT", formatTXT) != 0;
	pdfPagePerFile = ReadInt(ini, "PDFUmArquivoPorPagina", pdfPagePerFile) != 0;
	openFolderAfter = ReadInt(ini, "AbrirLocalAposImprimir", openFolderAfter) != 0;
	printerName = ReadStr(ini, "ImpressoraWindows", printerName);
	convertEncodingInIni = ReadInt(ini, "ConversaoPravets", -1) != -1;
	convertEncoding = ReadInt(ini, "ConversaoPravets", convertEncoding) != 0;
	rawToPrinter = ReadInt(ini, "ImpressoraRAW", rawToPrinter) != 0;
	appendSingleFile = ReadInt(ini, "JuntarNumArquivo", appendSingleFile) != 0;
	filterUnprintable = ReadInt(ini, "FiltrarNaoImprimiveis", filterUnprintable) != 0;

	nameMode = Clamp(ReadInt(ini, "NomeModo", nameMode), NAME_APP, NAME_APP_TYPED);
	typedName = ReadStr(ini, "NomeDigitado", typedName);
	affixMode = Clamp(ReadInt(ini, "PrefixoSufixo", affixMode), AFFIX_NONE, AFFIX_SUFFIX);
	affixDate = ReadInt(ini, "ComporData", affixDate) != 0;
	affixText = ReadInt(ini, "ComporTexto", affixText) != 0;
	affixSeq = ReadInt(ini, "ComporSequencial", affixSeq) != 0;
	affixTextValue = ReadStr(ini, "Texto", affixTextValue);
	seqStart = (UINT)Clamp(ReadInt(ini, "SequencialInicio", seqStart), 0, 999999999);
	seqDigits = (UINT)Clamp(ReadInt(ini, "SequencialDigitos", seqDigits), 1, 9);
	separator = ReadStr(ini, "Separador", separator);
}

void PrintSettings::Save() const
{
	const std::string ini = GetIniPath();

	WriteInt(ini, "OitoBits", eightBit);
	WriteInt(ini, "OciosidadeSegundos", idleSeconds);

	WriteInt(ini, "Destino", destination);
	WriteInt(ini, "JanelaAntesDeImprimir", askBeforePrint);
	WriteInt(ini, "JanelaImpressaoWindows", showWindowsPrintDialog);

	WriteInt(ini, "PapelModo", paperMode);
	WriteInt(ini, "PapelPadrao", paperDefault);
	WriteInt(ini, "PapelUltimo", paperLast);

	WriteInt(ini, "EstiloModo", styleMode);
	WriteInt(ini, "EstiloPadrao", styleDefault);
	WriteInt(ini, "EstiloUltimo", styleLast);

	WriteStr(ini, "Pasta", folder);
	WriteInt(ini, "SubpastaPorPrograma", subfolderPerProgram);
	WriteInt(ini, "FormatoPDF", formatPDF);
	WriteInt(ini, "FormatoPRN", formatPRN);
	WriteInt(ini, "FormatoTXT", formatTXT);
	WriteInt(ini, "PDFUmArquivoPorPagina", pdfPagePerFile);
	WriteInt(ini, "AbrirLocalAposImprimir", openFolderAfter);
	WriteStr(ini, "ImpressoraWindows", printerName);
	WriteInt(ini, "ConversaoPravets", convertEncoding);
	WriteInt(ini, "ImpressoraRAW", rawToPrinter);
	WriteInt(ini, "JuntarNumArquivo", appendSingleFile);
	WriteInt(ini, "FiltrarNaoImprimiveis", filterUnprintable);

	WriteInt(ini, "NomeModo", nameMode);
	WriteStr(ini, "NomeDigitado", typedName);
	WriteInt(ini, "PrefixoSufixo", affixMode);
	WriteInt(ini, "ComporData", affixDate);
	WriteInt(ini, "ComporTexto", affixText);
	WriteInt(ini, "ComporSequencial", affixSeq);
	WriteStr(ini, "Texto", affixTextValue);
	WriteInt(ini, "SequencialInicio", seqStart);
	WriteInt(ini, "SequencialDigitos", seqDigits);
	WriteStr(ini, "Separador", separator);
}

}	// namespace Printer
