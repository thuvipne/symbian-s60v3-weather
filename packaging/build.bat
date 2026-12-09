@echo off
setlocal EnableExtensions

rem Override SDK or GCC paths via environment variables if installed elsewhere
if not defined S60_SDK set "S60_SDK=C:\S60\devices\S60_3rd_FP2_SDK_v1.1"
if not defined GCCE_DIR set "GCCE_DIR=C:\gcc-15.2.0"

set "GCC=%GCCE_DIR%\bin"
set "GCCLIB=%GCCE_DIR%\arm-none-symbianelf\lib"
set "GCCVERLIB=%GCCE_DIR%\lib\gcc\arm-none-symbianelf\15.2.0"
set "INC=%S60_SDK%\epoc32\include"
set "LIB=%S60_SDK%\epoc32\release\armv5\lib"
set "UREL=%S60_SDK%\epoc32\release\armv5\urel"
set "TOOLS=%S60_SDK%\epoc32\tools"
set "CPP=%S60_SDK%\epoc32\gcc\bin\cpp.exe"

for %%I in ("%~dp0..") do set "ROOT=%%~fI"
set "SRC=%ROOT%\src"
set "RES=%ROOT%\resources"
set "PKG=%ROOT%\packaging"
set "OUT=%ROOT%\out"
if not exist "%OUT%" mkdir "%OUT%"

echo === [1/6] Compile WeatherApp.rss ===
"%CPP%" -lang-c++ -undef -DLANGUAGE_01 -D_UNICODE -I "%RES%" -I "%INC%" "%RES%\WeatherApp.rss" -o "%OUT%\WeatherApp.rpp"
if errorlevel 1 exit /b 1
"%TOOLS%\rcomp.exe" -u -o"%OUT%\ForecaWeather_2000E028.r01" -h"%OUT%\WeatherApp.rsg" -s"%OUT%\WeatherApp.rpp" -i"%RES%\WeatherApp.rss"
if errorlevel 1 exit /b 1

echo === [2/6] Compile WeatherApp_reg.rss and 2000e028_startup.rss ===
"%CPP%" -lang-c++ -undef -DLANGUAGE_01 -D_UNICODE -I "%RES%" -I "%OUT%" -I "%INC%" "%RES%\WeatherApp_reg.rss" -o "%OUT%\WeatherApp_reg.rpp"
if errorlevel 1 exit /b 1
"%TOOLS%\rcomp.exe" -u -o"%OUT%\ForecaWeather_2000E028_reg.r01" -s"%OUT%\WeatherApp_reg.rpp" -i"%RES%\WeatherApp_reg.rss"
if errorlevel 1 exit /b 1
"%CPP%" -lang-c++ -undef -DLANGUAGE_01 -D_UNICODE -I "%RES%" -I "%INC%" "%RES%\2000e028_startup.rss" -o "%OUT%\2000e028_startup.rpp"
if errorlevel 1 exit /b 1
"%TOOLS%\rcomp.exe" -u -o"%OUT%\2000e028_startup.rsc" -s"%OUT%\2000e028_startup.rpp" -i"%RES%\2000e028_startup.rss"
if errorlevel 1 exit /b 1

echo === [3/6] Compile C++ sources (ARMv5 EKA2 - Bilingual EN + AR) ===
set "CFLAGS=-O2 -std=gnu++98 -fpermissive -march=armv5t -marm -mapcs -msoft-float -fexceptions -fno-rtti -fshort-wchar -fno-threadsafe-statics -w -DAPP_LANG_EN_AR -D__SYMBIAN32__ -D__EPOC32__ -D__MARM__ -D__MARM_ARMV5__ -D__EABI__ -D__GCCE__ -D_UNICODE -DNDEBUG -D__SUPPORT_CPP_EXCEPTIONS__ -D__SERIES60_3X__ -D__SERIES60_32__ -D__S60_3X__ -D__S60_32__ -D__EXE__ -I "%SRC%" -I "%RES%" -I "%OUT%" -I "%INC%" -I "%INC%\libc" -include "%INC%\variant\symbian_os_v9.3.hrh" -include "%INC%\gcce\gcce.h""

echo   Compiling symbian_crt.cpp (no-builtin)...
"%GCC%\arm-none-symbianelf-g++.exe" %CFLAGS% -fno-builtin -fno-tree-loop-distribute-patterns -c "%SRC%\symbian_crt.cpp" -o "%OUT%\symbian_crt.o"
if errorlevel 1 exit /b 1

for %%F in (weather_model weather_gfx weather_net weather_cal weather_app) do (
    echo   Compiling %%F.cpp ...
    "%GCC%\arm-none-symbianelf-g++.exe" %CFLAGS% -c "%SRC%\%%F.cpp" -o "%OUT%\%%F.o"
    if errorlevel 1 exit /b 1
)

echo === [4/6] Link ELF ===
"%GCC%\arm-none-symbianelf-ld.exe" ^
  -L"%GCCLIB%" -L"%GCCVERLIB%" ^
  --target1-abs --no-undefined -nostdlib -shared ^
  -Ttext 0x8000 -Tdata 0x400000 ^
  --default-symver -soname "ForecaWeather_2000E028{000a0000}[2000e028].exe" ^
  --entry _E32Startup -u _E32Startup ^
  "%UREL%\eexe.lib" ^
  "%OUT%\symbian_crt.o" "%OUT%\weather_model.o" "%OUT%\weather_gfx.o" "%OUT%\weather_net.o" "%OUT%\weather_cal.o" "%OUT%\weather_app.o" ^
  "%LIB%\avkon.dso" "%LIB%\eikcore.dso" "%LIB%\eikcoctl.dso" "%LIB%\eikcdlg.dso" "%LIB%\eikdlg.dso" "%LIB%\eikctl.dso" ^
  "%LIB%\cone.dso" "%LIB%\apparc.dso" "%LIB%\apgrfx.dso" "%LIB%\fbscli.dso" "%LIB%\bitgdi.dso" ^
  "%LIB%\gdi.dso" "%LIB%\ws32.dso" "%LIB%\egul.dso" "%LIB%\bafl.dso" "%LIB%\efsrv.dso" ^
  "%LIB%\esock.dso" "%LIB%\insock.dso" "%LIB%\commdb.dso" "%LIB%\calinterimapi.dso" "%LIB%\euser.dso" ^
  "%UREL%\usrt2_2.lib" ^
  "%LIB%\dfpaeabi.dso" "%LIB%\dfprvct2_2.dso" "%LIB%\drtaeabi.dso" "%LIB%\scppnwdl.dso" "%LIB%\drtrvct2_2.dso" ^
  -lsupc++ -lgcc ^
  -o "%OUT%\ForecaWeather_2000E028.elf"
if errorlevel 1 exit /b 1

echo === [5/6] Convert ELF to E32 EXE ===
"%TOOLS%\elf2e32.exe" ^
  --sid=0x2000e028 --version=10.0 --heap=0x00020000,0x00800000 --stack=0x00010000 ^
  --uid1=0x1000007a --uid2=0x100039ce --uid3=0x2000e028 --vid=0x00000000 ^
  --capability=LocalServices+NetworkServices+ReadUserData+WriteUserData+UserEnvironment ^
  --fpu=softvfp --targettype=EXE ^
  --output="%OUT%\ForecaWeather_2000E028.exe" ^
  --elfinput="%OUT%\ForecaWeather_2000E028.elf" ^
  --linkas="ForecaWeather_2000E028{000a0000}[2000e028].exe" ^
  --libpath="%LIB%"
if errorlevel 1 exit /b 1

echo === [6/6] Package SIS ===
pushd "%PKG%"
"%TOOLS%\makesis.exe" Weather_E72.pkg "%OUT%\Weather_E72_v4_9_EN_AR_unsigned.sis"
if errorlevel 1 (popd & exit /b 1)
if defined SIGN_CER if defined SIGN_KEY (
    echo Signing SISX with %SIGN_CER% ...
    "%TOOLS%\signsis.exe" "%OUT%\Weather_E72_v4_9_EN_AR_unsigned.sis" "%OUT%\Weather_E72_v4_9_EN_AR_ZuNZu.sisx" "%SIGN_CER%" "%SIGN_KEY%"
    if errorlevel 1 (popd & exit /b 1)
)
popd

echo === BUILD COMPLETE! ===
exit /b 0
