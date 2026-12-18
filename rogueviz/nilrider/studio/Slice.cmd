@echo off
setlocal
cd /d "%~dp0" || exit /b 1
python -B -X utf8 "%~dp0capture_slice.py" %*
set "STATUS=%ERRORLEVEL%"
if "%~1"=="" pause
exit /b %STATUS%
