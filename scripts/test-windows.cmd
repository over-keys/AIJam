@echo off
setlocal
rem x64 VS developer shell, JUCE 8.0.12 and a patched audio.cpp checkout.
rem Compile both Windows front ends without linking CUDA or loading any model.
if "%~2"=="" exit /b 2
set "headers=/I"%~1\modules" /I"%~2\include""
set "options=/nologo /std:c++17 /EHsc /utf-8 /Zs /bigobj /DJUCE_GLOBAL_MODULE_SETTINGS_INCLUDED=1 /DJUCE_WEB_BROWSER=0 /DJUCE_USE_CURL=0 /DAIJAM_VERSION_STRING=\"test\""
cl %options% %headers% /DNOMINMAX /DWIN32_LEAN_AND_MEAN /DJUCE_ASIO=0 /DAIJAM_PLUGIN_DYNAMIC=1 /DJUCE_VST3_CAN_REPLACE_VST2=0 src\Plugin.cpp || exit /b 1
cl %options% %headers% /DJUCE_ASIO=1 /DAUDIOCPP_USE_DLL src\Main.cpp || exit /b 1
for %%f in (tests\*_test.cpp) do (
    cl /nologo /std:c++17 /EHsc /utf-8 /O2 /Itests\mock /Fo"%TEMP%\%%~nf.obj" /Fe"%TEMP%\%%~nf.exe" "%%f" || exit /b 1
    "%TEMP%\%%~nf.exe" || exit /b 1
)
