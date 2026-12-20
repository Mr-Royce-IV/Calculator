@echo off
rem Double-click to build and start the calculator localhost server in WSL.
rem Optional: run_server.bat 9000   to use a different port.
cd /d "%~dp0"
wsl -d Ubuntu bash ./run_server.sh %*
pause
