@echo off
setlocal
cd /d "%~dp0"
if not defined VSCMD_VER call "%ProgramFiles(x86)%\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat" || exit /b 1
if not exist build mkdir build
pushd build
set "mh=..\third_party\minhook"
cl /nologo /c /O2 /MT /W3 /I"%mh%\include" "%mh%\src\buffer.c" "%mh%\src\hook.c" "%mh%\src\trampoline.c" "%mh%\src\hde\hde64.c" || exit /b 1
set "args=/nologo /std:c++20 /O2 /MT /EHsc /W4 /WX /I%mh%\include ..\QuickEntry.cpp buffer.obj hook.obj trampoline.obj hde64.obj user32.lib"
cl %args% /LD /Fe:QuickEntry.dll || exit /b 1
if /i "%~1"=="test" (
  cl %args% /DTEST_ENTRY /Fe:check.exe || exit /b 1
  check.exe "%~2" "%~3" || exit /b 1
)
popd
