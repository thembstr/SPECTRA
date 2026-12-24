@echo off
setlocal DisableDelayedExpansion
if "%~1"=="" goto usage
if not exist "%~1" goto usage
where ffmpeg.exe >nul 2>&1
if errorlevel 1 (
    echo Video export needs FFmpeg on PATH. Live visualisation works without it.
    pause
    exit /b 1
)
if exist "%~dpn1-Orbit.mp4" (
    echo The output already exists. Choose another name or move the existing MP4.
    pause
    exit /b 1
)
set "size=1280 720"
set "vid=1280x720"
if /i "%~2"=="portrait" (
    set "size=720 1280"
    set "vid=720x1280"
)
set "preset="
if not "%~3"=="" set preset="%~f3"
"%~dp0spectra_orbit_render.exe" "%~f1" %size% 60 %preset% | ffmpeg.exe -n -hide_banner -f rawvideo -pixel_format bgr24 -video_size %vid% -framerate 60 -i pipe:0 -i "%~f1" -map 0:v:0 -map 1:a:0 -c:v libx264 -crf 15 -preset fast -pix_fmt yuv420p -vf "scale=in_range=full:out_range=tv:out_color_matrix=bt709" -colorspace bt709 -color_trc bt709 -color_primaries bt709 -movflags +faststart -c:a aac -b:a 256k -shortest "%~dpn1-Orbit.mp4"
if errorlevel 1 (
    echo Export failed. Check your WAV, optional workspace and FFmpeg installation.
    pause
    exit /b 1
)
echo Saved "%~dpn1-Orbit.mp4"
exit /b 0
:usage
echo Drop a stereo or mono WAV onto Render-Orbit.cmd, or run
echo Render-Orbit.cmd song.wav [landscape or portrait] [workspace.spectra]
pause
exit /b 1
