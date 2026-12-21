@echo off
call "F:\Visual Studio 应用\VC\Auxiliary\Build\vcvars64.bat" >nul
cd /d "%~dp0"
cl /nologo /O2 /MT /W3 /EHsc /DUNICODE /D_UNICODE uninst.cpp /link /SUBSYSTEM:WINDOWS /OUT:uninst.exe user32.lib shell32.lib