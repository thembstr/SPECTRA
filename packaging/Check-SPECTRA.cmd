@echo off
setlocal
pushd "%~dp0"
if errorlevel 1 exit /b 1
"SPECTRA Desktop.exe" --check-desktop
if errorlevel 1 goto failed
"SPECTRA Desktop.exe" --check-desktop --scale-125
if errorlevel 1 goto failed
checks\spectra_tests.exe
if errorlevel 1 goto failed
checks\spectra_live_test.exe
if errorlevel 1 goto failed
checks\spectra_clock_test.exe
if errorlevel 1 goto failed
checks\spectra_orbit_test.exe
if errorlevel 1 goto failed
checks\spectra_phosphor_test.exe
if errorlevel 1 goto failed
checks\spectra_workspace_test.exe
if errorlevel 1 goto failed
checks\spectra_link_test.exe
if errorlevel 1 goto failed
checks\spectra_vst_host.exe "SPECTRA.vst3\Contents\x86_64-win\SPECTRA.vst3"
if errorlevel 1 goto failed
echo SPECTRA passed the signal, workspace, local link, and VST3 passthrough checks.
popd
exit /b 0
:failed
echo A SPECTRA check failed. The failing test is printed above.
popd
exit /b 1

