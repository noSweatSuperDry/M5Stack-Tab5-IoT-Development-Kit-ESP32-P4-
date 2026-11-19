@echo off
rem Starts the NoSweat PC Deck agent in the system tray (no console window).
if not exist "%~dp0.venv\Scripts\pythonw.exe" (
  echo Run setup-agent.ps1 first.
  pause
  exit /b 1
)
start "" "%~dp0.venv\Scripts\pythonw.exe" "%~dp0deck_agent.py"
