# Упаковка приложения ACF (`*.app`) для AXC F 2000 EA

Все инструменты сборки и упаковки находятся в репозитории `ptusa_main`;
внешние репозитории не требуются.

Сценарий `package-acf-app.cmake` вызывает упаковщик
`tools/mkapp-pac.sh`. В режиме `remote` образ контейнера
(`application container`) и файловая система `squashfs`
собираются на контроллере. Готовый пакет приложения (`*.app`)
раскладывается в `bin\apps` и в
`bin\install\<устройство>\<конфигурация>\app`.
Остальные режимы описаны в разделе
[«Режимы упаковки»](#режимы-упаковки).

## Состав каталога

| Файл | Назначение |
|---|---|
| `mkapp-pac.sh` | упаковщик: на сборочной машине в каталоге `IOL_WORK` готовит квадлет (`quadlet`) и манифест приложения (`app_info.json`) и проверяет квадлет и манифест; режим `local` на Linux собирает образ и `squashfs` на сборочной машине; режим `remote` копирует готовые квадлет и манифест на контроллер, где собираются образ и `squashfs`, и забирает пакет в `bin\apps\<имя>-<версия>.app` |
| `package-acf-app.cmake` | обвязка: режим, проверки, вызов упаковщика, раскладка пакета в `bin\install\<устройство>\<конфигурация>\app` |
| `package-acf-app.cmd` | запуск из консоли без CMake-пресета |
| `local-settings.cmake` | локальные адрес контроллера и ключ (файл не попадает в git) |
| `local-settings.example.cmake` | образец локальных настроек |

## Запуск

| Способ | Команда |
|---|---|
| из Visual Studio | цель **`acf_package`** в *CMake Targets View* → Build (рядом с `ptusa_main`, `install_app`) |
| из консоли CMake | `cmake --build --preset build-windows-AXCF2000-2026-LTS-Acf-Debug --target acf_package` |
| из проводника или консоли | `tools\package-acf-app.cmd [конфигурация] [версия] ["аргументы запуска"]` |

Примеры вызова сценария `package-acf-app.cmd`:

```cmd
tools\package-acf-app.cmd
tools\package-acf-app.cmd Debug
tools\package-acf-app.cmd Debug "" "-d main.plua"
tools\package-acf-app.cmd Release "" "" 192.0.2.10
```

## Режимы упаковки

Упаковщик `tools/mkapp-pac.sh` собирает формат пакета в одном
из трёх режимов. Переменная `IOL_MODE` или аргумент `-DMODE`
сценария `package-acf-app.cmake` задаёт режим. По умолчанию
выбран режим `remote`: образ контейнера (`application container`)
собирается на контроллере.

Источники режима по убыванию приоритета: аргумент `-DMODE`,
переменная `IOL_MODE` в `tools/local-settings.cmake`,
окружение `IOL_MODE`.

| Режим | Что делает | Контроллер | SDK | Время |
|---|---|---|---|---|
| `check` | Пишет квадлет (`quadlet`) и манифест приложения (`app_info.json`), затем выполняет проверки. Образ и пакет приложения (`*.app`) не создаются. | нет | нет | секунды |
| `local` | Собирает образ и пакет приложения на Linux или в WSL. Нужны каталог `IOL_SDK`, `tar`, `sha256sum` и `mksquashfs` (пакет `squashfs-tools`). На Windows режим останавливается с сообщением о Linux. | нет | да | секунды |
| `remote` | Собирает образ и пакет приложения на контроллере. Режим выбран по умолчанию. | да | да | около минуты |

Упаковщик записывает квадлет и манифест в рабочий каталог
`IOL_WORK` (по умолчанию `bin/build/app/<имя>-<версия>`).
Режим `local` записывает поле `id` образа на сборочной машине.
Режим `remote` копирует квадлет и манифест на контроллер,
подставляет поле `id` образа на устройстве и проверяет
записанное поле `id`.

Идентификатор `IOL_IDENTIFIER` задаёт приложение на контроллере. Для
`ptusamain` значение постоянно: `10000000000001`. Переопределить можно
переменной окружения или в `tools\local-settings.cmake`.

Список проверок приведён в разделе
[«Проверки формата пакета»](#проверки-формата-пакета).

Примеры режима `check`:

```sh
IOL_MODE=check IOL_IDENTIFIER=10000000000001 sh tools/mkapp-pac.sh bin/build/AXCF2000-Acf/Debug/ptusa_main 26.11.11
```

```sh
ctest --test-dir bin/build/AXCF2000EA_2026.0 -R acf_package
```

```cmd
cmake -DMODE=check "-DVERSION=26.11.11" "-DIDENTIFIER=10000000000001" -P tools/package-acf-app.cmake
```

Режим `local` собирает образ и пакет приложения на Linux
или в WSL. Нужны каталог `IOL_SDK`, команды `tar`, `sha256sum`
и `mksquashfs` из пакета `squashfs-tools`. Сборка занимает
секунды. На Windows режим останавливается с сообщением
`Режим local требует Linux (tar, mksquashfs, права POSIX).`.

```sh
IOL_MODE=local IOL_SDK=/opt/pxc/sdks/AXCF2000EA/2026.0 IOL_IDENTIFIER=10000000000001 sh tools/mkapp-pac.sh bin/build/AXCF2000EA_2026.0/Release/ptusa_main 26.11.11
```

Конвейер CI для `AXCF2000EA` собирает пакет в режиме `local`
и публикует артефакт сборки `acf-app-AXCF2000EA`.

### Проверки формата пакета

Проверки выполняет функция `check_package` упаковщика.
При первом нарушении упаковщик печатает ошибку и завершается
с кодом 1.

1. Идентификатор состоит ровно из 14 цифр, например
   `10000000000001`.
2. Версия в манифесте имеет вид `<major>.<minor>.<patch>.0`;
   каждое из трёх чисел лежит в диапазоне от 0 до 255.
   Номер `26.11.11` даёт в манифесте строку `26.11.11.0`.
3. Поле `target` равно `AXC F 2000 EA`.
4. Поле `minfirmware_version` равно `26.0.0`.
5. Поле `id` — 12 шестнадцатеричных цифр, либо метка `@IMAGE_ID@`.
6. Квадлет содержит строку `Image=localhost/<имя>:<версия>`,
   и текст после двоеточия в имени образа совпадает с версией,
   переданной упаковщику, например `26.11.11`.
7. Строка `Exec=` присутствует, значение непустое и не содержит
   ни имя файла бинарника (`ptusa_main`), ни имя приложения
   (`ptusamain`).
8. Ни квадлет, ни манифест не содержат без учёта регистра
   фрагменты `password`, `id_rsa`, `.ppk` и `PRIVATE KEY`.
   Фрагмент `password` покрывает и `-password`.

## Сборка ACF и библиотеки PLCnext Engineer

Пресеты разделены по назначению:

| Пресет | Что собирается | Каталог сборки |
|---|---|---|
| `build-windows-AXCF2000-2026-LTS-Acf-Release` | `ptusa_main` для приложения ACF; пакет `*.app` собирается целью `acf_package` | `bin\build\AXCF2000-Acf` |
| `build-windows-AXCF2000-2026-LTS-Acf-Debug` | то же с отладочной информацией и аргументом `-d main.plua` | `bin\build\AXCF2000-Acf` |
| `build-windows-AXCF2000-2026-LTS-Release` | библиотека `PtusaPLCnextEngineer` для PLCnext Engineer; пакет `*.pcwlx` создаётся при `cmake --install` | `bin\build\AXCF2000EA_2026.0` |

Команды сборки:

```cmd
rem приложение ACF (Debug)
cmake --preset build-windows-AXCF2000-2026-LTS-Acf-Debug
cmake --build --preset build-windows-AXCF2000-2026-LTS-Acf-Debug

rem библиотека PLCnext Engineer
cmake --preset build-windows-AXCF2000-2026-LTS-Release
cmake --build --preset build-windows-AXCF2000-2026-LTS-Release --target PtusaPLCnextEngineer
```

Пресеты ACF самостоятельные: переменная `ARP_DEVICE` в таких сборках не
задаётся, поэтому генерация проекта PLCnext Engineer (`plcncli`) не
выполняется и библиотека `PtusaPLCnextEngineer` не создаётся. Путь к SDK
задан в скрытом пресете `ACF-default` (`c:/CLI/sdks/AXCF2000EA/2026.0`);
при другой установке SDK правится значение в
[CMakePresets.json](../CMakePresets.json).

Устройство и версия SDK для каталога установки заданы кэш-переменными
`PTUSA_ACF_DEVICE` (по умолчанию `AXCF2000EA`) и
`PTUSA_ACF_DEVICE_VERSION` (по умолчанию `26.0.4.13`); пакет
раскладывается в `bin\install\AXCF2000EA_26.0.4.13\<конфигурация>\app`.

## Сборка в Visual Studio

Visual Studio работает как фронтенд CMake: генератор `MinGW Makefiles`
и компилятор берутся из пресета, менять генератор на «Visual Studio»
не нужно. Требуются компонент `C++ CMake tools for Windows`, PLCnext SDK
и Git for Windows (команда `sh`).

1. `File → Open → Folder`, выбрать каталог репозитория.
2. В списке конфигураций выбрать `Windows AXCF2000EA 2026 LTS ACF
   Debug`. Пустой список или конфигурация от прошлой сборки — команда
   `Project → Delete Cache and Reconfigure`.
3. `View → CMake Targets View` → цель `ptusa_main` → `Build`.
4. `CMake Targets View` → цель `acf_package` → `Build` либо задача
   `AXCF: упаковать .app (реально, на контроллере)` в окне
   `Task Runner Explorer`.

Проверка без контроллера: задача `AXCF: упаковать .app (сухой прогон)`
или режим `check` (раздел [«Режимы упаковки»](#режимы-упаковки)).

Цель `acf_package` обращается к контроллеру по SSH. Ключ создаётся
один раз, команды выполняются в `cmd`:

```cmd
ssh-keygen -t ed25519 -f %USERPROFILE%\.ssh\axcf_ed25519 -N "" -C "ptusa@axcf"
type %USERPROFILE%\.ssh\axcf_ed25519.pub | ssh admin@192.0.2.10 "mkdir -p ~/.ssh && chmod 700 ~/.ssh && cat >> ~/.ssh/authorized_keys && chmod 600 ~/.ssh/authorized_keys"
ssh -i %USERPROFILE%\.ssh\axcf_ed25519 -o BatchMode=yes admin@192.0.2.10 date
```

Первая команда создаёт пару ключей в `%USERPROFILE%\.ssh` без парольной
фразы: упаковка запускается из Visual Studio или CMake и не может
запросить пароль. Вторая копирует публичный ключ на контроллер, пароль
`admin` запрашивается один раз. Третья печатает дату контроллера, код
возврата 0 подтверждает вход по ключу.

Адрес, ключ и команды `ssh`/`scp` записываются в
`tools\local-settings.cmake` (шаг 4 раздела
[«Создание ключа SSH»](#создание-ключа-ssh)); файл не попадает в git.

Результат упаковки: `bin\apps\ptusamain-<версия>.app` и копия
в `bin\install\AXCF2000EA_26.0.4.13\<конфигурация>\app`. Установка —
WBM → `System → App management` → `Install`.

## Сборка и упаковка на Linux и в WSL

Режим `local` собирает пакет без контроллера. Нужны Linux (WSL2
подходит), `mksquashfs` из `squashfs-tools`, `tar`, `sha256sum`
и каталог PLCnext SDK с sysroot `cortexa53-crypto-pxc-linux`.

```sh
sudo apt-get install -y squashfs-tools
```

### WSL2 с бинарником из Windows-сборки

```sh
IOL_MODE=local \
IOL_SDK=/mnt/c/CLI/sdks/AXCF2000EA/2026.0 \
IOL_WORK=$HOME/acf-work/ptusamain-26.11.11 \
sh tools/mkapp-pac.sh \
  /mnt/p/ptusa_main/bin/build/AXCF2000-Acf/Release/ptusa_main 26.11.11
```

Каталог `IOL_WORK` держится вне `/mnt`: на DrvFs `chmod` может
не примениться, а образу нужны права `755` на бинарник и загрузчик.
Для Debug-пакета добавляются `IOL_NAME=ptusamain_debug` и
`IOL_EXEC_ARGS='-d main.plua'`.

### Linux: сборка и упаковка

Для Linux есть отдельные пресеты `…-Acf-Release` и `…-Acf-Debug`:
`ARP_DEVICE` в таких сборках пустая, поэтому `plcncli` не запускается,
а `PTUSA_ACF_MODE=local` задаёт режим упаковки. Каталог сборки —
`bin/build/AXCF2000-Acf-linux`, отдельно от Windows-сборки.

```sh
cmake --preset build-linux-AXCF2000-2026-LTS-Acf-Release
cmake --build --preset build-linux-AXCF2000-2026-LTS-Acf-Release
cmake --build --preset build-linux-AXCF2000-2026-LTS-Acf-Package
```

Пакет появляется в `bin/apps/ptusamain-26.11.11.app`. Пресет
`…-Acf-Package` собирает только `acf_package` и не меняет
конфигурацию: используется та, которая настроена последней. Вместо
пресета можно выполнить `cmake --build bin/build/AXCF2000-Acf-linux
--target acf_package` после сборки `ptusa_main`.

Каталог SDK пресеты берут из `PLCNEXT_SDK_ROOT`
(`/opt/pxc/sdks/AXCF2000EA/2026.0`); при другой установке задайте
`-DPTUSA_ACF_SDK=<каталог>`. Пресет Engineer-сборки тоже собирает
`ptusa_main`, но требует `plcncli`, поэтому для упаковки удобнее
ACF-пресеты.

Результат проверяется распаковкой:
`unsquashfs -l bin/apps/<имя>-<версия>.app`.

### Что менять и где

| Что | Где |
|---|---|
| версия программы и пакета | `CMakeLists.txt`, `project(ptusa_main VERSION …)` |
| только версия пакета | `-DPTUSA_APP_VERSION=…` при конфигурации |
| имя пакета | `PTUSA_APP_NAME` в пресетах `…-Acf-*` |
| путь к SDK в Windows | пресет `ACF-default` в `CMakePresets.json` |
| путь к SDK в Linux и WSL | `PTUSA_ACF_SDK` или переменная `IOL_SDK` |
| режим упаковки | `PTUSA_ACF_MODE` (пусто — `remote`, `local` — Linux) |
| идентификатор приложения | `tools/mkapp-pac.sh`, значение по умолчанию |
| аргументы запуска | `PTUSA_APP_EXEC_ARGS` в пресете |
| адрес и ключ контроллера | `tools\local-settings.cmake`, не в git |

## Адрес контроллера

Адрес контроллера и ключ меняются перед каждым запуском цели
`acf_package`; пересборка проекта не требуется. Источники значений
перечислены по убыванию приоритета:

1. **`-DHOST` и `-DKEY`** — значения, которые передаёт цель или пресет:
   кэш-переменные CMake `PTUSA_APP_HOST` и `PTUSA_APP_SSH_KEY`;
2. **`tools\local-settings.cmake`** — локальный файл, не попадающий в git
   (образец: `tools\local-settings.example.cmake`); файл читается при
   запуске `acf_package`, реконфигурация не нужна;
3. **переменные окружения** `IOL_HOST`, `IOL_SSH_KEY`, `IOL_SSH`,
   `IOL_SCP`;
4. значения по умолчанию.

Пример файла `tools\local-settings.cmake`:

```cmake
set(IOL_HOST "192.0.2.10")
set(IOL_SSH_KEY "$ENV{USERPROFILE}/.ssh/axcf.ppk")
```

Разовые способы задать адрес:

```cmd
rem аргумент сценария .cmd
tools\package-acf-app.cmd Release "" "" 192.0.2.10 "" 192.0.2.10

rem кэш-переменная CMake, требуется реконфигурация
cmake --preset build-windows-AXCF2000-2026-LTS-Acf-Debug -DPTUSA_APP_HOST=192.0.2.10

rem прямой вызов сценария; в PowerShell значения -D с точками берутся в кавычки
cmake "-DCFG=Debug" "-DVERSION=26.11.11" "-DHOST=192.0.2.10" -P tools/package-acf-app.cmake
```

## Создание ключа SSH

Ключ создаётся один раз на рабочую машину. Требуются клиент OpenSSH
(проверка: `where ssh`) и пароль `admin` от контроллера; пароль нужен
только на шаге 2.

### Шаг 1. Генерация ключа

Команда выполняется в `cmd`: в PowerShell пустой аргумент `-N ""`
теряется.

```cmd
ssh-keygen -t ed25519 -f %USERPROFILE%\.ssh\axcf_ed25519 -N "" -C "ptusa@axcf"
```

В каталоге `%USERPROFILE%\.ssh` появятся два файла:

| Файл | Назначение |
|---|---|
| `axcf_ed25519` | закрытый ключ; передавать и копировать в репозиторий нельзя |
| `axcf_ed25519.pub` | публичный ключ; файл копируется на контроллер |

Парольная фраза (`passphrase`) не задаётся намеренно: упаковка запускается
из Visual Studio или CMake без интерактивного ввода. При необходимости
парольной фразы работа идёт через `ssh-agent`, автоматизация усложняется.

### Шаг 2. Копирование публичного ключа на контроллер

```cmd
type %USERPROFILE%\.ssh\axcf_ed25519.pub | ssh admin@192.0.2.10 "mkdir -p ~/.ssh && chmod 700 ~/.ssh && cat >> ~/.ssh/authorized_keys && chmod 600 ~/.ssh/authorized_keys"
```

Пароль `admin` запрашивается один раз. Вариант через WinSCP: вход по
паролю, каталог `/home/admin/.ssh` с правами `700`, файл `authorized_keys`
с правами `600`; строка публичного ключа вставляется в файл одной строкой.

### Шаг 3. Проверка входа по ключу

```cmd
ssh -i %USERPROFILE%\.ssh\axcf_ed25519 -o BatchMode=yes admin@192.0.2.10 date
```

Ожидаемый результат — дата контроллера и код возврата 0. При первом
подключении `ssh` запрашивает подтверждение ключа узла (`host key`):
ответ `yes` либо параметр `-o StrictHostKeyChecking=accept-new`.

### Шаг 4. Запись настроек в `tools\local-settings.cmake`

```cmake
file(TO_CMAKE_PATH "$ENV{USERPROFILE}" HOME_DIR)
set(IOL_HOST "admin@192.0.2.10")
set(IOL_SSH "ssh -i ${HOME_DIR}/.ssh/axcf_ed25519 -o BatchMode=yes -o StrictHostKeyChecking=accept-new admin@192.0.2.10")
set(IOL_SCP "scp -i ${HOME_DIR}/.ssh/axcf_ed25519 -o BatchMode=yes -o StrictHostKeyChecking=accept-new")
```

Команду `file(TO_CMAKE_PATH ...)` выполняет `sh`, поэтому путь должен
содержать прямые слэши.

### Шаг 5. Проверка упаковкой

```cmd
cmake --build bin\build\AXCF2000-Acf --target acf_package
```

Признаки успеха: строки `1. Копирую программу и библиотеки на
контроллер`, `2. Собираю образ и пакет на контроллере` и
`Готово: ...bin\apps\ptusamain-<версия>.app`.

### Вариант с PuTTY

- `plink` 0.79 не читает ключ OpenSSH нового формата и сообщает
  `Unable to use key file … (new format)`. Ключ конвертируется в формат
  `.ppk` в `puttygen`: Load → `axcf_ed25519` → Save private key. В части
  сборок конвертация из командной строки завершается без файла, надёжен
  графический режим.
- Другой вариант — ключ RSA в формате PEM:
  `ssh-keygen -t rsa -b 3072 -m PEM -f %USERPROFILE%\.ssh\axcf_rsa`.
  Формат PEM читает `plink`.
- В `local-settings.cmake` достаточно строки
  `set(IOL_SSH_KEY "${HOME_DIR}/.ssh/axcf.ppk")`; переменные `IOL_SSH` и
  `IOL_SCP` при таком варианте не задаются.

### Частые ошибки

| Симптом | Причина | Что делать |
|---|---|---|
| `Permission denied (publickey)` | ключ отсутствует в `authorized_keys`, неверные права или не тот файл | повторить шаг 2, проверить `-i` и `ls -l ~/.ssh` на контроллере |
| `Unable to use key file … (new format)` | `plink` не понимает ключ ed25519 OpenSSH | конвертировать ключ в `.ppk` через `puttygen` или работать через `ssh` и `scp` |
| `Host key verification failed` | нет записи в `known_hosts` | параметр `-o StrictHostKeyChecking=accept-new` или команда `ssh-keygen -R <адрес>` |
| упаковка останавливается на запросе пароля | ключ создан с парольной фразой | пересоздать ключ без пароля (шаг 1) |
| `mkdir: cannot create directory` на шаге 2 | нет прав в домашнем каталоге | вход как `admin`, каталог `/home/admin` |

Закрытый ключ нельзя копировать в репозиторий и на общие ресурсы;
публичный ключ копировать можно. Для отзыва ключа строка удаляется из
`/home/admin/.ssh/authorized_keys`, затем шаги 1–4 повторяются.

Реальные адреса и пути к ключам хранятся только в
`tools\local-settings.cmake` (файл не попадает в git). В документации
используются заглушки: `192.0.2.10` — адрес из диапазона,
зарезервированного для примеров.

## Параметры подключения

| Переменная | Назначение |
|---|---|
| `IOL_SDK` | каталог PLCnext SDK (по умолчанию `C:/CLI/sdks/AXCF2000EA/2026.0`) |
| `IOL_HOST` | адрес контроллера, например `192.0.2.10` |
| `IOL_SSH_KEY` | ключ PuTTY `*.ppk` |
| `IOL_SSH` и `IOL_SCP` | команды целиком; переопределяют `IOL_HOST` и `IOL_SSH_KEY` |
| `IOL_IDENTIFIER` | идентификатор приложения, 14 цифр (по умолчанию `10000000000001`) |
| `IOL_EXEC_ARGS` | аргументы запуска в квадлете, например `-d main.plua` |
| `IOL_DRYRUN=1` | сухой прогон (`dry run`): `ssh` и `scp` заменяются на `echo`, проверки наличия SDK и бинарника пропускаются; в режимах `check` и `remote` пакет не создаётся; в режиме `local` сухой прогон завершается ошибкой, для проверки без сборки нужен `IOL_MODE=check` |
| `IOL_MODE` | режим упаковки: `check`, `local` или `remote`; по умолчанию `remote` |
| `IOL_WORK` | рабочий каталог квадлета и манифеста; по умолчанию `bin/build/app/<имя>-<версия>` |

Пароли и ключи в репозитории не хранятся.

## Порядок работы сценария

Порядок зависит от режима
([см. режимы упаковки](#режимы-упаковки)).

Режим `remote`:

1. проверяет бинарник
   (`bin\build\AXCF2000-Acf\<конфигурация>\ptusa_main`), SDK,
   `sh` (Git for Windows) и формат версии
   (`<major>.<minor>.<patch>`, каждое число от 0 до 255);
2. вызывает `mkapp-pac.sh`: упаковщик пишет квадлет и манифест
   локально, проверяет формат, копирует программу и библиотеки
   на контроллер, собирает образ (`podman import`), пакует
   `squashfs` и забирает пакет в `bin\apps`; если библиотека
   из sysroot не найдена, упаковка завершается ошибкой;
3. копирует пакет в
   `bin\install\AXCF2000EA_26.0.4.13\<конфигурация>\app`;
4. печатает путь к пакету и напоминание об установке в WBM.

Режим `local` (только Linux):

1. проверяет ОС Linux и команды `tar`, `sha256sum`,
   `mksquashfs`;
2. проверяет каталог PLCnext SDK: библиотеки ищутся в `lib`,
   затем в `usr/lib`;
3. собирает корень образа: программа, библиотеки и `resolv.conf`;
4. собирает архив OCI и записывает поле `id` в манифест;
5. вызывает `check_package`;
6. пакует `squashfs` в `bin\apps\<имя>-<версия>.app`;
7. сценарий CMake копирует пакет в
   `bin\install\<устройство>\<конфигурация>\app`.

Режим `check` останавливается после проверок квадлета и манифеста
и не раскладывает пакет. Сухой прогон (`dry run`, `IOL_DRYRUN=1`)
заменяет `ssh` и `scp` на `echo` и не проверяет наличие SDK
и бинарника. В режимах `check` и `remote` пакет не создаётся.
В режиме `local` сухой прогон не поддерживается: для проверки
без сборки нужен `IOL_MODE=check`.

### Очистка

Остатки прошлых сборок удаляются автоматически:

- в режиме `remote` на контроллере удаляются `/tmp/<имя>-img`,
  `/tmp/<имя>-img.tar`, `/tmp/<имя>-app`, `/tmp/<имя>-meta`,
  `/tmp/<имя>-pack.sh`, `/tmp/<имя>` и `/tmp/<имя>.app` —
  перед копированием файлов и после переноса пакета;
- образы прошлых версий приложения удаляются в начале сборки
  образа; образ, занятый контейнером, остаётся, висячие образы
  убирает `podman image prune -f`.

Пакеты в `bin/apps` и `bin/install` не удаляются: готовые
артефакты остаются на месте. Установленное приложение удаляется
в WBM (`App management → Uninstall`), том `podman` — командой
`podman volume rm <имя>-data`, если данные не нужны.

## Имя, версия и аргументы запуска

Имя пакета задаёт кэш-переменная `PTUSA_APP_NAME`. Release-пресет
оставляет `ptusamain`, Debug-пресет задаёт `ptusamain_debug`: имена
различают файлы пакетов, теги образов и тома данных. Идентификатор
у обоих пакетов один (`10000000000001`), поэтому в WBM одновременно
находится только одно приложение: установка Debug заменяет Release
и наоборот. Данные лежат в разных томах (`ptusamain-data`
и `ptusamain_debug-data`), каталог проекта `/main` общий.

Версия программы задаётся один раз — в `project(ptusa_main VERSION …)`
в `CMakeLists.txt` (строка 9), сейчас `2026.11.11.0`. Версия пакета
вычисляется из неё: год без века, месяц и день, то есть `26.11.11`,
в манифесте `26.11.11.0`. Ограничение ACF — каждое поле от 0 до 255,
поэтому год записывается двумя цифрами. При смене версии программы
кэш `PTUSA_APP_VERSION` обновляется автоматически при следующей
конфигурации; значение, заданное вручную, сохраняется. Вернуть
вычисление: `cmake -U PTUSA_APP_VERSION <каталог>`.

Других мест с версией нет: цель `acf_package` передаёт значение
в сценарий, а `tools\package-acf-app.cmd` берёт готовое значение
из `bin\build\AXCF2000-Acf\CMakeCache.txt`. При ручном вызове
`package-acf-app.cmake` аргумент `-DVERSION` обязателен.

Аргументы запуска задаёт `PTUSA_APP_EXEC_ARGS`. Пресет
`build-windows-AXCF2000-2026-LTS-Acf-Debug` задаёт значение `-d main.plua`,
поэтому `acf_package` из Debug-сборки создаёт отладочный пакет. Значения
переопределяются при конфигурации:

```cmd
cmake --preset build-windows-AXCF2000-2026-LTS-Acf-Debug -DPTUSA_APP_VERSION=26.11.12
```

## Автоупаковка после каждой сборки

Параметр `PTUSA_ACF_PACKAGE_AFTER_BUILD=ON` включает сборку пакета как
`POST_BUILD` цели `ptusa_main`:

```cmd
cmake --preset build-windows-AXCF2000-2026-LTS-Acf-Debug -DPTUSA_ACF_PACKAGE_AFTER_BUILD=ON
```

По умолчанию параметр выключен: упаковка в режиме `remote` требует
SSH-доступа и времени, поэтому на каждом изменении кода пакет
не собирается.

## Ограничения

- Режим `remote` собирает образ и `squashfs` на контроллере
  и требует SSH-доступ и каталог PLCnext SDK.
- Режим `local` собирает образ и пакет приложения на Linux
  или в WSL без контроллера. Нужны каталог PLCnext SDK,
  `tar`, `sha256sum` и `mksquashfs`. На Windows режим
  останавливается: права POSIX задаются только на Linux.
- Режим `check` обходится без контроллера и без SDK: упаковщик
  проверяет квадлет и манифест приложения.
- Сухой прогон (`dry run`, `IOL_DRYRUN=1`) заменяет `ssh` и
  `scp` на `echo` и пропускает проверки наличия SDK и бинарника.
  В режимах `check` и `remote` пакет не создаётся. В режиме
  `local` сухой прогон не поддерживается.
- Каталог `bin\` внесён в `.gitignore`: пакеты и двоичные
  исполняемые файлы в репозиторий не попадают.
- Установка на контроллер выполняется через WBM:
  System → App management → Install.
