// TestEpson: stand-alone test for the AppleWin Epson printer emulation.
//
// Usage:
//   TestEpson <input.prn> <outdir> [a4|a5|a3|a2|a1|a0] [font] [8bit]
//       Renders the dump, writes <outdir>\<name>.pdf, .txt and page PNG previews.
//   TestEpson --selftest
//       Runs unit checks for the file-naming logic.

#include "StdAfx.h"

#include "../../source/Printer/EpsonPrinter.h"
#include "../../source/Printer/PrintOutput.h"
#include "../../source/Printer/PrintSettings.h"
#include "zlib.h"

std::string g_sProgramDir = ".\\";

// The tests do not read or save settings: stand-ins for AppleWin's Registry.cpp
bool RegLoadString(LPCTSTR, LPCTSTR, bool, LPTSTR, uint32_t) { return false; }
bool RegLoadValue(LPCTSTR, LPCTSTR, bool, uint32_t*) { return false; }
void RegSaveString(LPCTSTR, LPCTSTR, bool, const std::string&) {}

// Stand-in for NTSC_CharSet.cpp: the video ROM is read from the resource folder
unsigned char csbits_enhanced2e[2][256][8];

static std::vector<BYTE> ReadFile(const char* path)
{
	std::vector<BYTE> data;
	FILE* f = NULL;
	if (fopen_s(&f, path, "rb") != 0 || !f) return data;
	fseek(f, 0, SEEK_END);
	long n = ftell(f);
	fseek(f, 0, SEEK_SET);
	data.resize(n);
	if (n) fread(data.data(), 1, n, f);
	fclose(f);
	return data;
}

static void PutBE32(std::string& s, uint32_t v)
{
	s.push_back((char)(v >> 24)); s.push_back((char)(v >> 16)); s.push_back((char)(v >> 8)); s.push_back((char)v);
}

static void PngChunk(std::string& png, const char* type, const std::string& data)
{
	PutBE32(png, (uint32_t)data.size());
	std::string td = std::string(type, 4) + data;
	png += td;
	PutBE32(png, (uint32_t)crc32(0, (const Bytef*)td.data(), (uInt)td.size()));
}

// Write a page as an 8-bit grayscale PNG, downscaled by 'scale' (box filter)
static bool WritePng(const Printer::Page& page, int scale, const std::string& path, int cropW = 0, int cropH = 0)
{
	const int w = (cropW ? cropW : page.Width()) / scale, h = (cropH ? cropH : page.Height()) / scale;
	std::string raw;
	raw.reserve((size_t)(w + 1) * h);
	for (int y = 0; y < h; y++)
	{
		raw.push_back(0);	// filter: none
		for (int x = 0; x < w; x++)
		{
			int ink = 0;
			for (int yy = 0; yy < scale; yy++)
				for (int xx = 0; xx < scale; xx++)
				{
					const int px = x * scale + xx, py = y * scale + yy;
					if (page.Bits()[py * page.Stride() + (px >> 3)] & (0x80 >> (px & 7))) ink++;
				}
			raw.push_back((char)(255 - ink * 255 / (scale * scale)));
		}
	}
	uLongf clen = compressBound((uLong)raw.size());
	std::string comp(clen, '\0');
	compress2((Bytef*)&comp[0], &clen, (const Bytef*)raw.data(), (uLong)raw.size(), 6);
	comp.resize(clen);

	std::string png = "\x89PNG\r\n\x1a\n";
	std::string ihdr;
	PutBE32(ihdr, w); PutBE32(ihdr, h);
	ihdr += std::string("\x08\x00\x00\x00\x00", 5);	// 8-bit gray
	PngChunk(png, "IHDR", ihdr);
	PngChunk(png, "IDAT", comp);
	PngChunk(png, "IEND", "");
	std::string err;
	return Printer::WriteBinary(path, png.data(), png.size(), err);
}

static int g_failures = 0;
static void Check(bool cond, const char* what, const std::string& got)
{
	printf("%s %s -> \"%s\"\n", cond ? "[ ok ]" : "[FAIL]", what, got.c_str());
	if (!cond) g_failures++;
}

static int SelfTest()
{
	using namespace Printer;
	SYSTEMTIME st = {};
	st.wYear = 2026; st.wMonth = 12; st.wDay = 20; st.wHour = 14; st.wMinute = 35; st.wSecond = 2;

	PrintSettings s;
	s.affixMode = AFFIX_NONE;
	std::string n = BuildFileName(s, "PrintShop", "Cartao", st, -1);
	Check(n == "PrintShop", "nome do aplicativo, sem afixo", n);

	s.nameMode = NAME_TYPED;
	n = BuildFileName(s, "PrintShop", "Cartao", st, -1);
	Check(n == "Cartao", "nome digitado", n);

	s.nameMode = NAME_APP_TYPED;
	s.separator = " ";
	n = BuildFileName(s, "PrintShop", "Cartao", st, -1);
	Check(n == "PrintShop Cartao", "aplicativo + digitado, separador espaco", n);

	s.nameMode = NAME_APP;
	s.separator = "_";
	s.affixMode = AFFIX_SUFFIX;
	s.affixDate = false; s.affixText = true; s.affixSeq = true;
	s.affixTextValue = "v1"; s.seqDigits = 5;
	n = BuildFileName(s, "PrintShop", "", st, 7);
	Check(n == "PrintShop_v1_00007", "sufixo texto + sequencial 5 digitos", n);

	s.affixMode = AFFIX_PREFIX;
	s.seqDigits = 3;
	n = BuildFileName(s, "PrintShop", "", st, 12);
	Check(n == "v1_012_PrintShop", "prefixo texto + sequencial", n);

	s.affixDate = true; s.affixText = false; s.affixSeq = false;
	n = BuildFileName(s, "PrintShop", "", st, -1);
	Check(n.find('/') == std::string::npos && n.find(':') == std::string::npos && n.find("PrintShop") != std::string::npos,
		"data sem / e :", n);

	n = SanitizeFileName("a:b/c*d?. ");
	Check(n == "a-b-c-d-", "caracteres invalidos", n);

	// Folder layout
	s.folder = "C:\\Saida";
	s.subfolderPerProgram = true;
	s.formatPDF = true; s.formatPRN = false; s.formatTXT = false;
	auto t = GetOutputTargets(s, "PrintShop");
	Check(t.size() == 1 && t[0].folder == "C:\\Saida\\PrintShop", "um formato: sem subpasta de formato", t.empty() ? "" : t[0].folder);
	s.formatPRN = true;
	t = GetOutputTargets(s, "PrintShop");
	Check(t.size() == 2 && t[0].folder == "C:\\Saida\\PrintShop\\PDF" && t[1].folder == "C:\\Saida\\PrintShop\\PRN",
		"dois formatos: subpastas PDF e PRN", t.size() == 2 ? t[0].folder + " | " + t[1].folder : "");

	// Sequence continuation
	char tmp[MAX_PATH];
	GetTempPathA(MAX_PATH, tmp);
	std::string dir = std::string(tmp) + "TestEpsonSeq";
	CreateDirectoryA(dir.c_str(), NULL);
	s.folder = dir; s.subfolderPerProgram = false;
	s.formatPDF = true; s.formatPRN = false; s.formatTXT = false;
	s.affixMode = AFFIX_SUFFIX; s.affixDate = true; s.affixText = false; s.affixSeq = true; s.seqStart = 1; s.seqDigits = 3;
	auto targets = GetOutputTargets(s, "Prog");
	std::string err;
	for (const char* f : { "Prog_01-01-26 10-00-00_004.pdf", "Prog_02-01-26 10-00-00_009.pdf", "Outro_1-1_050.pdf" })
		WriteBinary(dir + "\\" + f, "x", 1, err);
	long long next = FindNextSequence(s, "Prog", "", targets);
	Check(next == 10, "sequencial continua apos o maior existente (009 -> 10)", std::to_string(next));
	s.seqStart = 50;
	next = FindNextSequence(s, "Prog", "", targets);
	Check(next == 50, "sequencial respeita o valor inicial maior", std::to_string(next));
	for (const char* f : { "Prog_01-01-26 10-00-00_004.pdf", "Prog_02-01-26 10-00-00_009.pdf", "Outro_1-1_050.pdf" })
		DeleteFileA((dir + "\\" + f).c_str());
	RemoveDirectoryA(dir.c_str());

	// Writing jobs (ProcessJob)
	{
		const std::string jd = std::string(tmp) + "TestEpsonJob";
		CreateDirectoryA(jd.c_str(), NULL);
		auto clean = [&]()
		{
			WIN32_FIND_DATAA fd;
			HANDLE h = FindFirstFileA((jd + "\\*.*").c_str(), &fd);
			if (h != INVALID_HANDLE_VALUE)
			{
				do { if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) DeleteFileA((jd + "\\" + fd.cFileName).c_str()); }
				while (FindNextFileA(h, &fd));
				FindClose(h);
			}
		};
		auto exists = [&](const char* f) { return GetFileAttributesA((jd + "\\" + f).c_str()) != INVALID_FILE_ATTRIBUTES; };
		auto size = [&](const char* f) { return ReadFile((jd + "\\" + f).c_str()).size(); };
		clean();

		const char text2[] = "PAGINA 1\r\n\x0c" "PAGINA \x1b" "E2\r\n";	// 2 pages, ESC E = bold
		PrintJob job;
		job.data.assign(text2, text2 + sizeof(text2) - 1);
		job.programName = "Prog";
		job.time = st;
		job.settings.destination = DEST_FILES;
		job.settings.folder = jd;
		job.settings.subfolderPerProgram = false;
		job.settings.formatPDF = true; job.settings.formatPRN = false; job.settings.formatTXT = false;
		job.settings.pdfPagePerFile = true;
		job.settings.affixMode = AFFIX_SUFFIX; job.settings.affixDate = false; job.settings.affixText = false;
		job.settings.affixSeq = true; job.settings.seqStart = 1; job.settings.seqDigits = 2;
		job.settings.separator = " ";

		ProcessJob(job, err, nullptr);
		Check(exists("Prog 01.pdf") && exists("Prog 01_2.pdf"), "PDF por pagina: Prog 01.pdf + Prog 01_2.pdf", err);
		ProcessJob(job, err, nullptr);
		Check(exists("Prog 02.pdf") && exists("Prog 02_2.pdf") && !exists("Prog 01 (2).pdf"),
			"separador espaco: proxima impressao vira 02, nao (2)", err);
		clean();

		job.settings.formatPDF = false; job.settings.formatTXT = true;
		job.settings.affixSeq = false; job.settings.affixMode = AFFIX_NONE;
		job.settings.filterUnprintable = false;
		ProcessJob(job, err, nullptr);
		Check(size("Prog.txt") == job.data.size(), "TXT sem filtro: todos os bytes recebidos", std::to_string(size("Prog.txt")));
		clean();

		job.settings.filterUnprintable = true;
		job.settings.appendSingleFile = true;
		job.settings.affixMode = AFFIX_SUFFIX; job.settings.affixSeq = true;
		ProcessJob(job, err, nullptr);
		const size_t one = size("Prog.txt");
		ProcessJob(job, err, nullptr);
		Check(one > 0 && size("Prog.txt") == 2 * one && !exists("Prog 01.txt"),
			"juntar num arquivo: 2 impressoes no mesmo Prog.txt", std::to_string(one) + " -> " + std::to_string(size("Prog.txt")));
		clean();
		RemoveDirectoryA(jd.c_str());
	}

	// FX-80 / FX-100: columns per line (an automatic wrap adds a line to the text)
	{
		auto lines = [](PrinterModel model, PaperType paper, const std::string& setup, int cols, bool eightBit = false)
		{
			const std::string text = setup + std::string(cols, 'X') + "\r\n";
			RenderOptions o;
			o.model = model; o.paper = paper; o.eightBit = eightBit;
			RenderResult r;
			Render(std::vector<BYTE>(text.begin(), text.end()), o, r);
			int n = 0;
			for (char c : r.text) if (c == '\n') n++;
			return n;
		};
		auto check = [&](int got, int want, const char* what) { Check(got == want, what, std::to_string(got) + " linha(s)"); };
		const std::string cond = "\x0f";

		check(lines(PRINTER_FX80, PAPER_LETTER, "", 80), 1, "FX-80: 80 colunas em 1 linha");
		check(lines(PRINTER_FX80, PAPER_LETTER, "", 81), 2, "FX-80: 81 colunas quebram");
		check(lines(PRINTER_FX80, PAPER_LETTER, cond, 132), 1, "FX-80 condensado: 132 colunas em 1 linha");
		check(lines(PRINTER_FX100, PAPER_FANFOLD, "", 136), 1, "FX-100: 136 colunas em 1 linha");
		check(lines(PRINTER_FX100, PAPER_FANFOLD, "", 137), 2, "FX-100: 137 colunas quebram");
		check(lines(PRINTER_FX100, PAPER_FANFOLD, cond, 233), 1, "FX-100 condensado: 233 colunas em 1 linha");
		check(lines(PRINTER_FX100, PAPER_FANFOLD, cond, 234), 2, "FX-100 condensado: 234 colunas quebram");
		check(lines(PRINTER_FX100, PAPER_LETTER, "", 81), 2, "FX-100 em Carta: quebra em 80 colunas");
		check(lines(PRINTER_FX80, PAPER_FANFOLD, "", 81), 2, "FX-80 nao usa o papel de 14 7/8");
		check(lines(PRINTER_FX100, PAPER_FANFOLD, "\x1bQ\x84", 132), 1, "FX-100 ESC Q 132: 132 colunas em 1 linha");
		check(lines(PRINTER_FX100, PAPER_FANFOLD, "\x1bQ\x84", 133), 2, "FX-100 ESC Q 132: 133 quebram");
		check(lines(PRINTER_FX100, PAPER_FANFOLD, "\x1bQ\x84", 133, true), 2, "FX-100 ESC Q 132 com 8 bits: 133 quebram");
		check(lines(PRINTER_FX100, PAPER_FANFOLD, "\x1bQ\xD0", 81), 2, "FX-100 ESC Q 80 com o bit alto do Apple: 81 quebram");

		PrintSettings ps;
		ps.printerModel = PRINTER_FX100; ps.paperMode = CHOICE_FIXED; ps.paperDefault = PAPER_FANFOLD;
		Check(ps.EffectivePaper() == PAPER_FANFOLD, "FX-100 usa o papel de 14 7/8", "");
		ps.printerModel = PRINTER_FX80;
		Check(ps.EffectivePaper() == PAPER_LETTER, "FX-80: 14 7/8 volta para Carta", "");
		ps.paperMode = CHOICE_LAST; ps.paperLast = PAPER_FANFOLD;
		Check(ps.EffectivePaper() == PAPER_LETTER, "FX-80: ultimo papel 14 7/8 volta para Carta", "");
	}

	// Line feeds and margin
	{
		auto render = [](const std::string& text, TextStyle style, RenderResult& r)
		{
			RenderOptions o;
			o.style = style;
			Render(std::vector<BYTE>(text.begin(), text.end()), o, r);
		};
		auto firstInk = [](const Page& p)
		{
			for (int x = 0; x < p.Width(); x++)
				for (int y = 0; y < p.Height(); y++)
					if (p.Bits()[y * p.Stride() + (x >> 3)] & (0x80 >> (x & 7))) return x;
			return -1;
		};
		RenderResult r;
		render("A\rB\rC\r", STYLE_FX80, r);
		Check(r.text == "A\r\nB\r\nC\r\n", "sem LF: cada CR avanca a linha", r.text);
		render("\x1b" "Q\x0a" "A\rB\rC\r", STYLE_FX80, r);
		Check(r.text == "A\r\nB\r\nC\r\n", "0x0A como parametro nao e LF", r.text);
		render("A\r\nB\r\nC\r\n", STYLE_FX80, r);
		Check(r.text == "A\r\nB\r\nC\r\n", "com LF: sem avanco a mais", r.text);
		render(std::string(81, 'X') + "\rB\r", STYLE_FX80, r);
		Check(r.text == std::string(80, 'X') + "\r\nX\r\nB\r\n", "quebra automatica nao conta como LF", r.text);

		const TextStyle styles[] = { STYLE_FX80, STYLE_WINFONT, STYLE_APPLE40, STYLE_APPLE80 };
		for (TextStyle st2 : styles)
		{
			render("H\r", st2, r);
			const int x0 = r.pages.empty() ? -1 : firstInk(*r.pages[0]);
			render("\x1bl\x05H\r", st2, r);
			const int x1 = r.pages.empty() ? -1 : firstInk(*r.pages[0]);
			Check(x0 >= 0 && x1 - x0 == 5 * 36, ("ESC l vale na mesma linha, estilo " + std::to_string(st2)).c_str(), std::to_string(x1 - x0) + " pontos");
		}
	}

	printf("\n%d falha(s)\n", g_failures);
	return g_failures ? 1 : 0;
}

static void LoadVideoRom(const char* exe)
{
	std::string path = exe;	// test\TestEpson\out\TestEpson.exe
	path = path.substr(0, path.find_last_of("\\/") + 1) + "..\\..\\..\\resource\\Apple2e_Enhanced_Video.rom";
	const std::vector<BYTE> rom = ReadFile(path.c_str());
	if (rom.size() < 0x800) { printf("ROM de video nao encontrada: %s\n", path.c_str()); return; }
	for (int i = 0; i < 0x800; i++)
		csbits_enhanced2e[0][i >> 3][i & 7] = rom[i] ^ 0xff;
}

int main(int argc, char** argv)
{
	char exe[MAX_PATH] = "";
	GetModuleFileNameA(NULL, exe, MAX_PATH);
	LoadVideoRom(exe);

	if (argc >= 2 && strcmp(argv[1], "--selftest") == 0)
		return SelfTest();

	if (argc < 3)
	{
		printf("Uso: TestEpson <entrada.prn> <pasta_saida> [a4|legal|fanfold|...] [fx100] [font|font=Nome|apple40|apple80] [8bit]\n       TestEpson --selftest\n");
		return 2;
	}

	Printer::RenderOptions opts;
	for (int i = 3; i < argc; i++)
	{
		if (!_stricmp(argv[i], "a4")) opts.paper = Printer::PAPER_A4;
		if (!_stricmp(argv[i], "legal")) opts.paper = Printer::PAPER_LEGAL;
		if (!_stricmp(argv[i], "fanfold")) opts.paper = Printer::PAPER_FANFOLD;
		if (!_stricmp(argv[i], "fx100")) opts.model = Printer::PRINTER_FX100;
		if (!_stricmp(argv[i], "a5")) opts.paper = Printer::PAPER_A5;
		if (!_stricmp(argv[i], "a3")) opts.paper = Printer::PAPER_A3;
		if (!_stricmp(argv[i], "a2")) opts.paper = Printer::PAPER_A2;
		if (!_stricmp(argv[i], "a1")) opts.paper = Printer::PAPER_A1;
		if (!_stricmp(argv[i], "a0")) opts.paper = Printer::PAPER_A0;
		if (!_stricmp(argv[i], "font")) opts.style = Printer::STYLE_WINFONT;
		if (!_strnicmp(argv[i], "font=", 5)) { opts.style = Printer::STYLE_WINFONT; opts.fontName = argv[i] + 5; }
		if (!_stricmp(argv[i], "apple40")) opts.style = Printer::STYLE_APPLE40;
		if (!_stricmp(argv[i], "apple80")) opts.style = Printer::STYLE_APPLE80;
		if (!_stricmp(argv[i], "8bit")) opts.eightBit = true;
	}

	std::vector<BYTE> data = ReadFile(argv[1]);
	if (data.empty()) { printf("Nao foi possivel ler %s\n", argv[1]); return 1; }

	Printer::RenderResult r;
	DWORD t0 = GetTickCount();
	Printer::Render(data, opts, r);
	DWORD t1 = GetTickCount();

	std::string base = argv[1];
	size_t slash = base.find_last_of("\\/");
	if (slash != std::string::npos) base = base.substr(slash + 1);
	size_t dot = base.find_last_of('.');
	if (dot != std::string::npos) base = base.substr(0, dot);
	std::string out = std::string(argv[2]) + "\\" + base;

	std::string err;
	bool ok = Printer::WritePdf(r, out + ".pdf", base, err);
	if (!r.text.empty()) Printer::WriteBinary(out + ".txt", r.text.data(), r.text.size(), err);
	for (size_t i = 0; i < r.pages.size(); i++)
		WritePng(*r.pages[i], 4, out + "_p" + std::to_string(i + 1) + ".png");
	if (!r.pages.empty())
		WritePng(*r.pages[0], 1, out + "_zoom.png", 1500, 760);

	printf("%s: %u bytes, %u pagina(s), %u caracteres de texto, render %lu ms, pdf %s %s\n",
		base.c_str(), (unsigned)data.size(), (unsigned)r.pages.size(), (unsigned)r.text.size(), t1 - t0,
		ok ? "ok" : "ERRO", err.c_str());
	return ok ? 0 : 1;
}
