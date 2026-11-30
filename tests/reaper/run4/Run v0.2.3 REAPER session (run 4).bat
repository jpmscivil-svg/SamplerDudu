@echo off
rem Sampler Dudu v0.2.3 - REAPER run 4, ISOLATED portable test REAPER only (this folder: Documents\SamplerDudu-M0).
rem Your normal REAPER, its settings, projects and plugins are not touched.
rem Pass 1 (any PC, offline renders): per-output tones, routing script 1.3 on the real API, Stop all sounds,
rem          project recall of a portable kit with automation (also after clearing the plugin's cache), v2 state recall.
rem Pass 2 (only where the RME is set up, i.e. reaper.ini.manual_asio exists): live playback at the driver's own
rem          buffer (512 on the RME), underruns counted. The isolated REAPER's settings are put back afterwards.
setlocal
set "WS=%~dp0"
set "WS=%WS:~0,-1%"
set "ST=%WS%\v023_stage"
powershell -NoProfile -Command "if (Get-Process reaper -ErrorAction SilentlyContinue | Where-Object { $_.Path -like '*SamplerDudu-M0*' }) { exit 1 }"
if errorlevel 1 ( echo The isolated test REAPER is still open - please close it, then run this again. & pause & exit /b 1 )
if not exist "%ST%\plugins\Sampler Dudu Test.vst3" ( echo v0.2.3 files missing in v023_stage - tell Claude. & pause & exit /b 1 )
rem the isolated REAPER's own settings point at this folder (also after it was copied to another PC or user)
powershell -NoProfile -Command "$ws='%WS%'; foreach ($f in @('%WS%\Reaper\reaper.ini','%WS%\Reaper\reaper.ini.manual_asio','%WS%\Reaper\reaper.ini.bak_run3')) { if (Test-Path $f) { $t = Get-Content $f; $t = $t -replace 'C:\\Users\\[^\\]+\\Documents\\SamplerDudu-M0', $ws; Set-Content -Path $f -Value $t -Encoding ASCII } }"
copy /Y "%WS%\Reaper\reaper.ini" "%WS%\Reaper\reaper.ini.bak_run4" >nul
if not exist "%WS%\plugins\m1_v022" robocopy "%WS%\plugins\m1" "%WS%\plugins\m1_v022" /E /NFL /NDL /NJH /NJS >nul
robocopy "%ST%\plugins" "%WS%\plugins\m1" /E /IS /IT /NFL /NDL /NJH /NJS >nul
copy /Y "%ST%\dudu_m1.lua" "%WS%\Reaper\Scripts\dudu_m1.lua" >nul
if not exist "%WS%\beta" mkdir "%WS%\beta"
copy /Y "%ST%\SamplerDudu_RoutingSync.lua" "%WS%\beta\SamplerDudu_RoutingSync.lua" >nul
robocopy "%ST%\m1" "%WS%\m1" /E /IS /IT /NFL /NDL /NJH /NJS >nul
if not exist "%WS%\renders" mkdir "%WS%\renders"
if not exist "%WS%\logs" mkdir "%WS%\logs"
echo Pass 1 of 2: tests in the isolated REAPER (about 20-30 minutes). Please don't touch REAPER until it closes by itself.
> "%WS%\Reaper\Scripts\dudu_job.txt" echo suite:m1_scan,r4_tones,r4_script,r4_stop,r4_recall,b_state,b_cc,m1_recall,m1_rand,m1_loop2
start "" /wait "%WS%\Reaper\reaper.exe" -newinst
if "%SD_SKIP_DRIVER%"=="1" goto nodriver
if not exist "%WS%\Reaper\reaper.ini.manual_asio" goto nodriver
echo Pass 2 of 2: live playback on the studio driver at its own buffer (about 3 minutes).
powershell -NoProfile -Command "$t=Get-Content '%WS%\Reaper\reaper.ini.manual_asio'; $t = $t -replace '^asio_bsize_use=.*','asio_bsize_use=0'; Set-Content -Path '%WS%\Reaper\reaper.ini' -Value $t -Encoding ASCII"
> "%WS%\Reaper\Scripts\dudu_job.txt" echo suite:m1_driver
start "" /wait "%WS%\Reaper\reaper.exe" -newinst
:nodriver
copy /Y "%WS%\Reaper\reaper.ini.bak_run4" "%WS%\Reaper\reaper.ini" >nul
> "%WS%\Reaper\Scripts\dudu_job.txt" echo none
> "%ST%\RUN4_FINISHED.txt" echo %DATE% %TIME%
echo Finished. You can close this window.
pause
