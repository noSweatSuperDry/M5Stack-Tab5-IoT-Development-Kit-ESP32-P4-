@echo off
setlocal
cd /d "%~dp0"
rem Prefer the workspace's bundled Python (..\.tools); otherwise use Python from PATH.
rem The path is always quoted: the workspace folder name contains spaces and parentheses.
set "PY=%~dp0..\.tools\espressif\python_env\idf5.5_py3.12_env\Scripts\python.exe"
if exist "%PY%" goto have_python
set "PY="
for /f "delims=" %%P in ('where python 2^>nul') do if not defined PY set "PY=%%P"
if defined PY goto have_python
echo Python 3 was not found. Install it from https://www.python.org and try again.
pause
exit /b 1

:have_python
echo Scanning the Firmware folder...
"%PY%" make-catalog.py
if errorlevel 1 goto scan_failed
echo.
echo Opening http://localhost:8090 in your browser. Use Chrome or Edge.
echo Keep this window open while flashing. Press Ctrl+C to stop.
start "" http://localhost:8090/
"%PY%" -m http.server 8090 --bind 127.0.0.1
if errorlevel 1 (
  echo Server could not start. Is port 8090 already in use?
  pause
)
exit /b 0

:scan_failed
echo Could not scan the Firmware folder.
pause
exit /b 1
