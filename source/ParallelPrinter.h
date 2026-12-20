#pragma once

#include "Card.h"

class ParallelPrinterCard : public Card
{
public:
	ParallelPrinterCard(UINT slot) :
		Card(CT_GenericPrinter, slot)
	{
		if (m_slot == SLOT0)
			ThrowErrorInvalidSlot();

		m_inactivity = 0;
		m_jobActive = false;

		ResetDefaultOptions();
	}
	virtual ~ParallelPrinterCard() {}

	virtual void Destroy();
	virtual void Reset(const bool powerCycle);
	virtual void Update(const ULONG nExecutedCycles);
	virtual void InitializeIO(LPBYTE pCxRomPeripheral);

	static BYTE __stdcall IORead(WORD pc, WORD addr, BYTE bWrite, BYTE value, ULONG nExecutedCycles);
	static BYTE __stdcall IOWrite(WORD pc, WORD addr, BYTE bWrite, BYTE value, ULONG nExecutedCycles);

	static const std::string& GetSnapshotCardName();
	virtual void SaveSnapshot(YamlSaveHelper& yamlSaveHelper);
	virtual bool LoadSnapshot(YamlLoadHelper& yamlLoadHelper, UINT version);

	bool operator== (const ParallelPrinterCard& other) const
	{
		return m_szPrintFilename == other.m_szPrintFilename &&
			m_printerIdleLimit == other.m_printerIdleLimit &&
			m_bDumpToPrinter == other.m_bDumpToPrinter &&
			m_bConvertEncoding == other.m_bConvertEncoding &&
			m_bFilterUnprintable == other.m_bFilterUnprintable &&
			m_bPrinterAppend == other.m_bPrinterAppend;
	}

	// Copy configuration only (the config dialog copies whole card objects): the slot and
	// any print job in progress belong to the live card and must not be overwritten.
	ParallelPrinterCard& operator= (const ParallelPrinterCard& other)
	{
		if (this != &other)
		{
			m_szPrintFilename = other.m_szPrintFilename;
			m_printerIdleLimit = other.m_printerIdleLimit;
			m_bDumpToPrinter = other.m_bDumpToPrinter;
			m_bConvertEncoding = other.m_bConvertEncoding;
			m_bFilterUnprintable = other.m_bFilterUnprintable;
			m_bPrinterAppend = other.m_bPrinterAppend;
			m_bEnableDumpToRealPrinter = other.m_bEnableDumpToRealPrinter;
		}
		return *this;
	}
	ParallelPrinterCard(const ParallelPrinterCard& other) : Card(CT_GenericPrinter, other.m_slot)
	{
		m_inactivity = 0;
		m_jobActive = false;
		*this = other;
	}

	bool operator!= (const ParallelPrinterCard& other) const
	{
		return !operator==(other);
	}

	const std::string& GetFilename();
	void SetFilename(const std::string& prtFilename);
	UINT GetIdleLimit();	// from the printer settings (.ini)
	void SetIdleLimit(UINT value) { m_printerIdleLimit = value; }
	bool GetDumpToPrinter() { return m_bDumpToPrinter; }
	void SetDumpToPrinter(bool value) { m_bDumpToPrinter = value; }
	bool GetConvertEncoding() { return m_bConvertEncoding; }
	void SetConvertEncoding(bool value) { m_bConvertEncoding = value; }
	bool GetFilterUnprintable() { return m_bFilterUnprintable; }
	void SetFilterUnprintable(bool value) { m_bFilterUnprintable = value; }
	bool GetPrinterAppend() { return m_bPrinterAppend; }
	void SetPrinterAppend(bool value) { m_bPrinterAppend = value; }
	bool GetEnableDumpToRealPrinter() { return m_bEnableDumpToRealPrinter; }
	void SetEnableDumpToRealPrinter(bool value) { m_bEnableDumpToRealPrinter = value; }	// Set by cmd-line only

	void ResetDefaultOptions()
	{
		m_printerIdleLimit = 10;
		m_bDumpToPrinter = false;
		m_bConvertEncoding = false;
		m_bFilterUnprintable = false;
		m_bPrinterAppend = false;
		m_bEnableDumpToRealPrinter = false;
	}

	void GetRegistryConfig();
	void SetRegistryConfig();

private:
	void StartJob();
	void EndJob();
	bool IsLineOpen() const;

	uint32_t m_inactivity;
	bool m_jobActive;				// receiving a print job
	std::vector<BYTE> m_jobData;	// raw bytes of the current job
	std::string m_szPrintFilename;

	UINT m_printerIdleLimit;
	bool m_bDumpToPrinter;
	bool m_bConvertEncoding;
	bool m_bFilterUnprintable;
	bool m_bPrinterAppend;
	bool m_bEnableDumpToRealPrinter;	// Set by cmd-line: -printer-real
};
