@echo off
rem Installs deskclock_pc.py for the current user on Windows: own Python environment + start at login (no window).
rem   install_windows.bat              install / update
rem   install_windows.bat uninstall
setlocal
set "DIR=%LOCALAPPDATA%\DeskClockPC"
set "LNK=%APPDATA%\Microsoft\Windows\Start Menu\Programs\Startup\DeskClockPC.lnk"

if /I "%~1"=="uninstall" goto uninstall

where py >nul 2>nul && (set "PY=py -3") || (set "PY=python")
%PY% --version >nul 2>nul || (echo Python 3 is not installed. Get it from https://www.python.org/downloads/ and tick "Add Python to PATH". & exit /b 1)

mkdir "%DIR%" 2>nul
copy /Y "%~dp0deskclock_pc.py" "%DIR%\" >nul
copy /Y "%~dp0requirements.txt" "%DIR%\" >nul
%PY% -m venv "%DIR%\venv" || (echo Could not create the Python environment. & exit /b 1)
"%DIR%\venv\Scripts\python.exe" -m pip install --quiet --upgrade pip
"%DIR%\venv\Scripts\python.exe" -m pip install --quiet -r "%DIR%\requirements.txt" || (echo Could not install the packages. & exit /b 1)

rem stop an older copy, make the start-at-login shortcut, start now
powershell -NoProfile -Command "Get-CimInstance Win32_Process | Where-Object { $_.CommandLine -like '*deskclock_pc.py*' } | ForEach-Object { Stop-Process -Id $_.ProcessId -Force }"
powershell -NoProfile -Command "$s=(New-Object -ComObject WScript.Shell).CreateShortcut('%LNK%'); $s.TargetPath='%DIR%\venv\Scripts\pythonw.exe'; $s.Arguments='\"%DIR%\deskclock_pc.py\" --log \"%DIR%\deskclock_pc.log\"'; $s.WorkingDirectory='%DIR%'; $s.WindowStyle=7; $s.Save()"
start "" "%DIR%\venv\Scripts\pythonw.exe" "%DIR%\deskclock_pc.py" --log "%DIR%\deskclock_pc.log"

echo.
echo Installed and running (no window). Messages are in %DIR%\deskclock_pc.log
echo To upload firmware or use a serial monitor, close the program first: run  install_windows.bat uninstall  (or end "pythonw.exe" in Task Manager).
exit /b 0

:uninstall
powershell -NoProfile -Command "Get-CimInstance Win32_Process | Where-Object { $_.CommandLine -like '*deskclock_pc.py*' } | ForEach-Object { Stop-Process -Id $_.ProcessId -Force }"
del "%LNK%" 2>nul
rmdir /S /Q "%DIR%" 2>nul
echo Removed.
exit /b 0
