@echo off
cd /d "%~dp0"
set "DSH_PY=%LocalAppData%\Programs\DeepSeek Harness\resources\runtime\primary-runtime\dependencies\python\python.exe"
if exist "%DSH_PY%" (
    "%DSH_PY%" server.py
) else (
    where py >nul 2>nul
    if not errorlevel 1 (
        py -3 server.py
    ) else (
        python server.py
    )
)
pause
