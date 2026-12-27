@echo off
cd /d "%~dp0"
RECORE-EffectCache.exe --stress
if errorlevel 1 (echo TEST FAILED) else (echo TEST PASSED)
pause

