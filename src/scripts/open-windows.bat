@echo off
REM ZamTok - opens 5 windows (each WSL in its own directory)
REM Usage: run this script from cmd after typing wsl
REM or double-click it in Explorer

start "CLIENT" cmd /k wsl -d Ubuntu-24.04 -e bash -c "cd /home/user/dev/ZamTok/src/CLIENT && exec bash"
start "SERVER" cmd /k wsl -d Ubuntu-24.04 -e bash -c "cd /home/user/dev/ZamTok/src/SERVER && exec bash"
start "release-1" cmd /k wsl -d Ubuntu-24.04 -e bash -c "cd /home/user/dev/ZamTok/src/release && exec bash"
start "release-2" cmd /k wsl -d Ubuntu-24.04 -e bash -c "cd /home/user/dev/ZamTok/src/release && exec bash"
start "pkg" cmd /k wsl -d Ubuntu-24.04 -e bash -c "cd /home/user/dev/ZamTok/pkg && exec bash"
