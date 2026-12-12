@echo off
rem Run from an x86 Native Tools Command Prompt for Visual Studio.
cd /d "%~dp0"
cl /nologo /std:c++latest /EHsc /MT /O2 /DNOMINMAX /D_WINDOWS /DUNICODE /D_UNICODE injector.cpp launcher.cpp /Fe:launcher.exe /link /SUBSYSTEM:WINDOWS /MANIFEST:EMBED "/MANIFESTUAC:level='requireAdministrator' uiAccess='false'" msimg32.lib gdi32.lib user32.lib shell32.lib advapi32.lib
