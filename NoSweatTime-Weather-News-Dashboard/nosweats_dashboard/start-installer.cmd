@echo off
setlocal
cd /d "%~dp0"
set "INSTALLER_PYTHON=%~dp0..\..\.tools\espressif\python_env\idf5.5_py3.12_env\Scripts\python.exe"
echo Open http://localhost:8080 in Chrome or Edge.
echo Keep this window open while installing. Press Ctrl+C to stop.
if exist "%INSTALLER_PYTHON%" (
  "%INSTALLER_PYTHON%" -m http.server 8080 --bind 127.0.0.1
) else (
  where py >nul 2>nul
  if errorlevel 1 (
    python -m http.server 8080 --bind 127.0.0.1
  ) else (
    py -3 -m http.server 8080 --bind 127.0.0.1
  )
)
if errorlevel 1 (
  echo Server could not start. Check Python 3 is installed and port 8080 is free.
  pause
)
