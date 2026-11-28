# Упаковка приложения ACF (`*.app`) для AXC F 2000 EA

Все инструменты сборки и упаковки находятся в репозитории `ptusa_main`;
внешние репозитории не требуются.

Сценарий `package-acf-app.cmake` автоматизирует шаг после сборки программы.
Образ контейнера (`application container`) и файловая система `squashfs`
собираются на контроллере сценарием `tools/mkapp-pac.sh`. Готовый пакет
приложения (`application package`, файл `*.app`) раскладывается в `bin\apps`
и в `bin\install\<устройство>\<конфигурация>\app`.

## Состав каталога

| Файл | Назначение |
|---|---|
| `mkapp-pac.sh` | упаковщик: копирует программу и библиотеки на контроллер, собирает образ (`podman import`), записывает квадлет (`quadlet`) и манифест приложения (`app_info.json`), пакует `squashfs`, забирает пакет в `bin\apps\<имя>-<версия>.app` |
| `package-acf-app.cmake` | обвязка: проверки, вызов упаковщика, раскладка пакета в `bin\install\<устройство>\<конфигурация>\app` |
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
tools\package-acf-app.cmd Debug 1.0.2
tools\package-acf-app.cmd Debug 1.0.2 "-d main.plua"
tools\package-acf-app.cmd Release 1.0.3
```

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
tools\package-acf-app.cmd Release 1.0.3 "" 192.0.2.10

rem кэш-переменная CMake, требуется реконфигурация
cmake --preset build-windows-AXCF2000-2026-LTS-Acf-Debug -DPTUSA_APP_HOST=192.0.2.10

rem прямой вызов сценария; в PowerShell значения -D с точками берутся в кавычки
cmake "-DCFG=Debug" "-DVERSION=1.0.2" "-DHOST=192.0.2.10" -P tools/package-acf-app.cmake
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
| `IOL_IDENTIFIER` | идентификатор приложения, 14 цифр (по умолчанию `10000000000002`) |
| `IOL_EXEC_ARGS` | аргументы запуска в квадлете, например `-d main.plua` |
| `IOL_DRYRUN=1` | сухой прогон (`dry run`): `ssh` и `scp` заменяются на `echo`, пакет не создаётся |

Пароли и ключи в репозитории не хранятся.

## Порядок работы сценария

1. проверяет бинарник
   (`bin\build\AXCF2000-Acf\<конфигурация>\ptusa_main`), SDK,
   `sh` (Git for Windows) и формат версии
   (`<major>.<minor>.<patch>`, каждое число не больше 255);
2. вызывает `mkapp-pac.sh`: копирует программу и библиотеки на
   контроллер, собирает образ (`podman import`), записывает квадлет и
   `app_info.json`, пакует `squashfs` и забирает пакет в `bin\apps`;
3. копирует пакет в
   `bin\install\AXCF2000EA_26.0.4.13\<конфигурация>\app`;
4. печатает путь к пакету и напоминание об установке в WBM.

## Версия и аргументы запуска

Версия пакета задаётся кэш-переменной `PTUSA_APP_VERSION` (по умолчанию
`1.0.2`), аргументы запуска — `PTUSA_APP_EXEC_ARGS`. Пресет
`build-windows-AXCF2000-2026-LTS-Acf-Debug` задаёт значение `-d main.plua`,
поэтому `acf_package` из Debug-сборки создаёт отладочный пакет. Значения
переопределяются при конфигурации:

```cmd
cmake --preset build-windows-AXCF2000-2026-LTS-Acf-Debug -DPTUSA_APP_VERSION=1.0.3
```

## Автоупаковка после каждой сборки

Параметр `PTUSA_ACF_PACKAGE_AFTER_BUILD=ON` включает сборку пакета как
`POST_BUILD` цели `ptusa_main`:

```cmd
cmake --preset build-windows-AXCF2000-2026-LTS-Acf-Debug -DPTUSA_ACF_PACKAGE_AFTER_BUILD=ON
```

По умолчанию параметр выключен: упаковка требует SSH-доступа и времени,
поэтому на каждом изменении кода пакет не собирается.

## Ограничения

- Без SSH-доступа к контроллеру пакет не собирается: образ и `squashfs`
  создаются на устройстве, иначе теряются POSIX-права файлов образа.
- Каталог `bin\` внесён в `.gitignore`: пакеты и двоичные исполняемые
  файлы в репозиторий не попадают.
- Установка на контроллер выполняется через WBM:
  System → App management → Install.
