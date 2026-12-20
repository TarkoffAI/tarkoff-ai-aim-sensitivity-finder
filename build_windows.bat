@echo off
rem Builds Tarkov AI Aim Lab on Windows with Visual Studio 2022 Build Tools + CMake,
rem runs the automated tests, and copies the portable exe to dist\.
setlocal
where cmake >nul 2>nul || (echo CMake not found. Install it from https://cmake.org/download/ and re-run. & exit /b 1)
cmake -S "%~dp0." -B "%~dp0build" -G "Visual Studio 17 2022" -A x64 || goto :fail
cmake --build "%~dp0build" --config Release --parallel || goto :fail
echo.
echo Running automated tests...
"%~dp0build\Release\tal_tests.exe" || (echo TESTS FAILED & exit /b 1)
if not exist "%~dp0dist" mkdir "%~dp0dist"
copy /y "%~dp0build\Release\TarkoffAimSensFinder.exe" "%~dp0dist\TarkoffAimSensFinder.exe" >nul
echo.
echo Done: dist\TarkoffAimSensFinder.exe
exit /b 0
:fail
echo Build failed.
exit /b 1
