@echo off
call "C:\Program Files\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvars64.bat" >nul && rc /nologo /fo payload.res payload.rc && cl /nologo /O2 /EHsc /MT /std:c++17 /DUNICODE /D_UNICODE /I. "..\launcher.cpp" payload.res /Fe"Barcode Cockpit Align.exe" /link /SUBSYSTEM:WINDOWS shell32.lib user32.lib
