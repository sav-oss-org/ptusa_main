@echo off
rem Упаковка приложения ACF (*.app) для AXC F 2000 EA.
rem
rem Применение:
rem     tools\package-acf-app.cmd [конфигурация] [версия] ["аргументы запуска"] [адрес контроллера]
rem
rem Примеры:
rem     tools\package-acf-app.cmd
rem     tools\package-acf-app.cmd Debug
rem     tools\package-acf-app.cmd Debug "" "-d main.plua"
rem     tools\package-acf-app.cmd Release "" "" 192.0.2.10
rem
rem Версия по умолчанию берётся из версии программы: 2026.11.11.0
rem даёт пакет 26.11.11. Имя Debug-пакета — ptusamain_debug.
rem
rem Адрес контроллера: если не задан аргументом, берётся из
rem tools\local-settings.cmake, затем из IOL_HOST.
rem
rem Параметры подключения (в репозиторий не попадают):
rem     IOL_SDK         каталог PLCnext SDK
rem     IOL_HOST        адрес контроллера
rem     IOL_SSH_KEY     ключ PuTTY (*.ppk)
rem     IOL_SSH/IOL_SCP команды целиком (переопределяют HOST/KEY)
rem     IOL_IDENTIFIER  идентификатор приложения (14 цифр)
rem     IOL_EXEC_ARGS   аргументы запуска в quadlet
rem     IOL_DRYRUN=1    сухой прогон (ssh/scp = echo)
rem     IOL_MODE        check, local (только Linux) или remote
rem     IOL_WORK        рабочий каталог квадлета и манифеста
rem
rem Из Visual Studio: цель CMake "acf_package" в CMake Targets View
rem (адрес — переменная PTUSA_APP_HOST пресета/кэша).
rem
rem Из консоли CMake:
rem     cmake --build --preset build-windows-AXCF2000-2026-LTS-Acf-Debug --target acf_package

setlocal
set "CFG=%~1"
if "%CFG%"=="" set "CFG=Debug"
set "VER=%~2"
if "%VER%"=="" (
  for /f "tokens=2 delims==" %%a in (
    'findstr /b /c:"PTUSA_APP_VERSION:STRING=" "%~dp0..\bin\build\AXCF2000-Acf\CMakeCache.txt" 2^>nul'
  ) do set "VER=%%a"
)
if "%VER%"=="" (
  echo Не задана версия пакета: укажите аргумент или настройте
  echo каталог bin\build\AXCF2000-Acf пресетом ACF.
  exit /b 1
)

set "VEROPT=-DVERSION=%VER%"
set "NAMEOPT="
if /i "%CFG%"=="Debug" set "NAMEOPT=-DNAME=ptusamain_debug"

set "EXECOPT="
if not "%~3"=="" set EXECOPT=-DEXEC_ARGS="%~3"
set "HOSTOPT="
if not "%~4"=="" set HOSTOPT=-DHOST="%~4"

cmake "-DCFG=%CFG%" %NAMEOPT% %VEROPT% %EXECOPT% %HOSTOPT% -P "%~dp0package-acf-app.cmake"
exit /b %ERRORLEVEL%
