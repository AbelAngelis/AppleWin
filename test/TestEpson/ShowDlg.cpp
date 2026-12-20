// ShowDlg: opens the printer dialogs straight from AppleWin.exe resources, for
// layout checks. Usage: ShowDlg <AppleWin.exe> <dialogId> [seconds]
#include <windows.h>
#include <commctrl.h>
#include <stdio.h>
#include <stdlib.h>
#pragma comment(lib, "comctl32.lib")
#pragma comment(lib, "user32.lib")

static INT_PTR CALLBACK Proc(HWND h, UINT m, WPARAM, LPARAM)
{
	if (m == WM_INITDIALOG)
	{
		// Typical texts so that the layout can be judged
		SetDlgItemTextA(h, 1164, "E:\\AppleWin\\Release\\Impressoes\\DOS 3.3 System Master - 680-0210-A\\DOS 3.3 System Master - 680-0210-A_20-12-2026 09-44-30.pdf");
		SetDlgItemTextA(h, 1169, "\"DOS 3.3 System Master - 680-0210-A\" terminou de imprimir (1234 bytes).\nConfira os dados e confirme a impressão.");
		SetDlgItemTextA(h, 1143, "E:\\AppleWin\\Release\\Impressoes");
		SetDlgItemTextA(h, 1141, "10");
		SetDlgItemTextA(h, 1160, "1");
		SetDlgItemTextA(h, 1161, "3");
		SetDlgItemTextA(h, 1163, "_");
		CheckDlgButton(h, 1131, BST_CHECKED);
		return TRUE;
	}
	if (m == WM_CLOSE) { PostQuitMessage(0); return TRUE; }
	return FALSE;
}

int main(int argc, char** argv)
{
	if (argc < 3) return 2;
	InitCommonControls();
	HMODULE mod = LoadLibraryExA(argv[1], NULL, LOAD_LIBRARY_AS_DATAFILE | LOAD_LIBRARY_AS_IMAGE_RESOURCE);
	if (!mod) { printf("load failed\n"); return 1; }
	HWND h = CreateDialogParamA(mod, MAKEINTRESOURCEA(atoi(argv[2])), NULL, Proc, 0);
	if (!h) { printf("dialog failed %lu\n", GetLastError()); return 1; }
	ShowWindow(h, SW_SHOWNOACTIVATE);
	SetTimer(NULL, 0, (argc > 3 ? atoi(argv[3]) : 60) * 1000, NULL);
	MSG msg;
	while (GetMessage(&msg, NULL, 0, 0))
	{
		if (msg.message == WM_TIMER && msg.hwnd == NULL) break;
		if (!IsDialogMessage(h, &msg)) { TranslateMessage(&msg); DispatchMessage(&msg); }
	}
	return 0;
}
