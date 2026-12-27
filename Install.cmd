@echo off
setlocal EnableExtensions DisableDelayedExpansion
title FrameORec - Steam Frame
pushd "%~dp0" || exit /b 1
set "payload=%CD%\v0.3.2\FrameORec-SteamFrame-arm64.pyz"
echo FrameORec   /   Steam Frame
echo.
echo Start SteamVR and finish any recording before installing.
echo SSH must be enabled on the headset. No administrator access needed.
echo.
where ssh.exe >nul 2>nul || goto :nossh
powershell.exe -NoProfile -Command "try { $sum = [Security.Cryptography.SHA256]::Create().ComputeHash([IO.File]::ReadAllBytes($env:payload)); if ([BitConverter]::ToString($sum).Replace('-','') -ne '6d0ed0fd31452918d0c3bdf19654b525b08f356c6d9aceaa3a0d844c076ca625') { exit 1 } } catch { exit 1 }"
if errorlevel 1 goto :corrupt
set "target=steamos@frame"
set /p "target=SSH user@host or saved alias [steamos@frame]: "
powershell.exe -NoProfile -Command "if ($env:target -cnotmatch '^[A-Za-z0-9_][A-Za-z0-9_.-]*(@[A-Za-z0-9][A-Za-z0-9_.-]*)?$') { exit 1 }"
if errorlevel 1 goto :address
ssh.exe -T -o ConnectTimeout=10 "%target%" "python3 -I -c 'import sys,shutil,tempfile,subprocess; p=tempfile.NamedTemporaryFile(); shutil.copyfileobj(sys.stdin.buffer,p); p.flush(); sys.exit(subprocess.call([sys.executable,\"-I\",p.name]))'" < "%payload%"
if errorlevel 1 goto :failed
echo.
echo Done. Restart SteamVR, then select FrameORec in the Steam menu.
popd
pause
exit /b 0

:nossh
echo Enable the Windows OpenSSH Client and try again.
goto :error
:corrupt
echo Package missing or corrupted. Check the release files or extract the entire ZIP.
goto :error
:address
echo Enter a hostname, SSH alias or user@host.
goto :error
:failed
echo Check SSH and the SteamVR session, then run Install.cmd again.
:error
popd
pause
exit /b 1
