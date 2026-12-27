@echo off
setlocal
cd /d "%~dp0"
where cl.exe >nul 2>nul
if errorlevel 1 (
  echo Open an x64 Native Tools Command Prompt for Visual Studio and run Build.cmd.
  exit /b 1
)
cl.exe /nologo /std:c++17 /EHsc /O2 /MT /W3 effect_cache.cpp /link /OUT:RECORE-EffectCache.exe d3d11.lib d3dcompiler.lib dxgi.lib
exit /b %errorlevel%

