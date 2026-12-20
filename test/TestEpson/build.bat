@echo off
rem Builds TestEpson.exe (requires a prior Release|Win32 build of the solution for zlib.lib)
setlocal
call "C:\Program Files\Microsoft Visual Studio\2022\Community\Common7\Tools\VsDevCmd.bat" -arch=x86 -no_logo >nul
cd /d "%~dp0"
if not exist out mkdir out
cl /nologo /EHsc /O2 /W3 /utf-8 /DWIN32 /D_CRT_SECURE_NO_WARNINGS /I. /I..\..\zlib ^
   TestEpson.cpp ..\..\source\Printer\EpsonPrinter.cpp ..\..\source\Printer\PrintOutput.cpp ..\..\source\Printer\PrintSettings.cpp ..\..\source\StrFormat.cpp ..\..\source\Language\Language.cpp ..\..\source\Language\LanguageTable.cpp ^
   /Foout\ /Feout\TestEpson.exe ^
   /link ..\..\Release\zlib.lib gdi32.lib user32.lib shell32.lib ole32.lib winspool.lib comdlg32.lib
