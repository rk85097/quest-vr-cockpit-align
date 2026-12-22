@echo off
call "C:\Program Files\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvars64.bat" >nul
cl /nologo /utf-8 /std:c++20 /EHsc /MD /O2 /DUNICODE /D_UNICODE /DWIN32_LEAN_AND_MEAN /DNOMINMAX /DXR_NO_PROTOTYPES /I"..\..\..\..\src" /I"..\..\..\..\third_party\openxr" /I"..\..\..\..\BarcodePOC\tools\msfs-sdk\include" /LD view.cpp /link /DEF:view.def "..\..\..\..\BarcodePOC\tools\msfs-sdk\lib\static\SimConnect.lib" ws2_32.lib shlwapi.lib shell32.lib user32.lib advapi32.lib
