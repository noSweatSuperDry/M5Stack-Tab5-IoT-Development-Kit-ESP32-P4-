@echo off
setlocal
cd /d "%~dp0"
rem Prefer the project's bundled Python when this folder sits inside D:\Tab5.
set "PY=%~dp0..\.tools\espressif\python_env\idf5.5_py3.12_env\Scripts\python.exe"
if not exist "%PY%" (
  where py >nul 2>nul && (set "PY=py -3") || (set "PY=python")
)
echo Scanning the Firmware folder...
%PY% make-catalog.py
if errorlevel 1 (
  echo Could not scan the Firmware folder. Check that Python 3 is installed.
  pause
  exit /b 1
)
echo.
echo Opening http://localhost:8090 in your browser. Use Chrome or Edge.
echo Keep this window open while flashing. Press Ctrl+C to stop.
start "" http://localhost:8090/
%PY% -m http.server 8090 --bind 127.0.0.1
if errorlevel 1 (
  echo Server could not start. Is port 8090 already in use?
  pause
)
