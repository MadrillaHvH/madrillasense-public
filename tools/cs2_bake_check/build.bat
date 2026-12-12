@echo off
rem Builds harness.exe (skeet/cs2_glove_bake.hpp) for check.py.
call "C:\Program Files\Microsoft Visual Studio\18\Insiders\VC\Auxiliary\Build\vcvars32.bat" >nul
cd /d "%~dp0"
cl /nologo /O2 /EHsc /std:c++20 /I ..\..\skeet harness.cpp /Fe:harness.exe
