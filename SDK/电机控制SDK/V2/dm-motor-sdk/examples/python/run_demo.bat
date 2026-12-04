@echo off
setlocal
set "HERE=%~dp0"
python "%HERE%run_demo.py" %*
exit /b %ERRORLEVEL%
