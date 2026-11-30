#!/bin/sh
# Упаковка управляющей программы ptusa_main в пакет приложения (*.app).
#
# Один упаковщик и три режима (переменная IOL_MODE, по умолчанию remote):
#   check  - квадлет, манифест и проверки, без контроллера и SDK;
#   local  - образ на Linux-машине (ещё не реализован);
#   remote - образ и пакет на контроллере.
#
# Применение:
#   sh tools/mkapp-pac.sh <бинарник> <версия> [каталог проекта]
#
# Обычно вызов идёт из цели CMake acf_package (см. tools/README.md):
#   cmake --build <каталог сборки> --target acf_package
#
# Аргументы бинарника и версии обязательны во всех режимах.
# Файл бинарника нужен в local и remote; режиму check хватает имени.
# IOL_DRYRUN=1 отключает проверку файла бинарника и каталога SDK.
#
# Переменные окружения:
#   IOL_MODE         check, local или remote (по умолчанию remote)
#   IOL_WORK         рабочий каталог квадлета и манифеста
#   IOL_IDENTIFIER   14 цифр, обязательно во всех режимах
#   IOL_SDK          каталог PLCnext SDK (режимы local и remote)
#   IOL_SSH          команда SSH с адресом и ключом (режим remote)
#   IOL_SCP          команда копирования без адреса (режим remote)
#   IOL_HOST         адрес контроллера, вид admin@<адрес> (remote)
#   IOL_EXEC_ARGS    строка Exec= в квадлете (по умолчанию main.plua)
#   IOL_PROJECT_DIR  каталог проекта на контроллере
#   IOL_NAME         имя приложения (по умолчанию ptusamain)
#   IOL_TARGET       имя контроллера в WBM (AXC F 2000 EA)
#   IOL_FIRMWARE     минимальная прошивка (по умолчанию 26.0.0)
#   IOL_DRYRUN       значение 1 - сухой прогон без SDK и без файла
#
# Пароли и ключи в скрипт не записываются, а приходят в IOL_SSH и IOL_SCP.

set -e

BINARY=${1:-}
VERSION=${2:-}
PROJECT_DIR=${3:-${IOL_PROJECT_DIR:-/home/admin/main}}

NAME=${IOL_NAME:-ptusamain}
IDENTIFIER=${IOL_IDENTIFIER:-}
TARGET=${IOL_TARGET:-AXC F 2000 EA}
FIRMWARE=${IOL_FIRMWARE:-26.0.0}
SDK=${IOL_SDK:-}
SSH=${IOL_SSH:-}
SCP=${IOL_SCP:-}
HOST=${IOL_HOST:-}
MODE=${IOL_MODE:-remote}
DRYRUN=${IOL_DRYRUN:-}
# Аргументы запуска программы в квадлете (строка Exec=).
# Для отладочного запуска: IOL_EXEC_ARGS='-d main.plua'.
EXEC_ARGS=${IOL_EXEC_ARGS:-main.plua}
OUT=bin/apps
WORK=${IOL_WORK:-bin/build/app/$NAME-$VERSION}
LIBS="$SDK/sysroots/cortexa53-crypto-pxc-linux/usr/lib"

usage() {
    echo 'Применение: sh tools/mkapp-pac.sh <бинарник> <версия> [каталог].'
    echo 'Режим IOL_MODE: check, local или remote (по умолчанию remote).'
    echo 'Подробности: tools/README.md.'
}

# Собирает корень образа в каталоге из аргумента: бинарник, библиотеки
# SDK и файл resolv.conf. Функция нужна режиму local.
# Режим remote собирает корень образа на контроллере и функцию не вызывает.
prepare_image() {
    image_dir=$1
    mkdir -p "$image_dir/lib" "$image_dir/usr/lib" "$image_dir/etc"
    cp "$BINARY" "$image_dir/$NAME"
    for image_lib in ld-linux-aarch64.so.1 libc.so.6 libm.so.6 \
            libstdc++.so.6 libgcc_s.so.1; do
        if [ -f "$LIBS/$image_lib" ]; then
            cp "$LIBS/$image_lib" "$image_dir/lib/$image_lib"
            cp "$LIBS/$image_lib" "$image_dir/usr/lib/$image_lib"
        else
            echo '   Нет библиотеки '"$image_lib"'.'
        fi
    done
    printf 'nameserver 127.0.0.1\n' >"$image_dir/etc/resolv.conf"
}

# Пишет квадлет в рабочий каталог.
write_quadlet() {
    cat >"$WORK/app/$NAME.container" <<EOF
[Unit]
Description=$NAME

[Container]
Image=localhost/$NAME:$VERSION
Network=host
WorkingDir=/main
Exec=$EXEC_ARGS
Volume=$PROJECT_DIR:/main:Z
Volume=$NAME-data:/data

[Service]
Restart=always

[Install]
WantedBy=default.target
EOF
}

# Пишет манифест приложения. Аргумент попадает в поле id образа.
write_manifest() {
    manifest_id=$1
    cat >"$WORK/app/app_info.json" <<EOF
{
  "plcnextapp": {
    "name": "$NAME",
    "identifier": "$IDENTIFIER",
    "version": "$VERSION.0",
    "target": "$TARGET",
    "minfirmware_version": "$FIRMWARE",
    "manufacturer": "PTUSA",
    "licensetype": "Free"
  },
  "datastorage": { "persistentdata": true, "temporarydata": true },
  "ocicontainer": {
    "images": [
      {
        "id": "$manifest_id",
        "name": "$NAME",
        "path": "$NAME-oci.tar"
      }
    ],
    "environmentVariables": [],
    "quadletFiles": [
      { "path": "$NAME.container", "type": "Main" }
    ]
  }
}
EOF
}

# Возвращает 0, если аргумент - целое число от 0 до 255.
part_in_byte() {
    part_raw=$1
    case $part_raw in
        ''|*[!0-9]*)
            return 1
            ;;
    esac
    part_num=$(printf '%s' "$part_raw" | sed 's/^0*//')
    if [ -z "$part_num" ]; then
        part_num=0
    fi
    case $part_num in
        [0-9]|[0-9][0-9])
            return 0
            ;;
        [0-9][0-9][0-9])
            if expr "$part_num" \> 255 >/dev/null 2>&1; then
                return 1
            fi
            return 0
            ;;
    esac
    return 1
}

# Проверяет квадлет и манифест. При первой ошибке печатает текст
# в stderr и возвращает 1.
check_package() {
    chk_quadlet=$WORK/app/$NAME.container
    chk_manifest=$WORK/app/app_info.json
    chk_base=${BINARY##*/}

    if [ ! -f "$chk_quadlet" ] || [ ! -f "$chk_manifest" ]; then
        echo 'Нет квадлета или манифеста в '"$WORK/app"'.' >&2
        return 1
    fi
    if [ -z "$chk_base" ]; then
        echo 'Не удалось получить имя бинарника.' >&2
        return 1
    fi

    chk_ident=$(sed -n \
        's/.*"identifier"[[:space:]]*:[[:space:]]*"\([^"]*\)".*/\1/p' \
        "$chk_manifest" | tr -d '\r')
    chk_marks=
    chk_id_ok=1
    chk_rest_id=$chk_ident
    while [ -n "$chk_rest_id" ]; do
        case $chk_rest_id in
            [0-9]*)
                ;;
            *)
                chk_id_ok=0
                break
                ;;
        esac
        chk_rest_id=${chk_rest_id#?}
        chk_marks=${chk_marks}x
        # Пятнадцать меток и больше - идентификатор длиннее 14 цифр.
        case $chk_marks in
            xxxxxxxxxxxxxxx*)
                chk_id_ok=0
                break
                ;;
        esac
    done
    case $chk_marks in
        xxxxxxxxxxxxxx)
            ;;
        *)
            chk_id_ok=0
            ;;
    esac
    if [ "$chk_id_ok" != 1 ]; then
        echo 'Идентификатор должен состоять ровно из 14 цифр.' >&2
        return 1
    fi
    echo '   ok: идентификатор из 14 цифр.'

    chk_version=$(sed -n \
        's/.*"version"[[:space:]]*:[[:space:]]*"\([^"]*\)".*/\1/p' \
        "$chk_manifest" | tr -d '\r')
    chk_rest=$chk_version
    chk_major=${chk_rest%%.*}
    chk_rest=${chk_rest#*.}
    chk_minor=${chk_rest%%.*}
    chk_rest=${chk_rest#*.}
    chk_patch=${chk_rest%%.*}
    chk_fourth=${chk_rest#*.}
    chk_ver_ok=0
    case $chk_version in
        *.*.*.*)
            case $chk_fourth in
                0)
                    if part_in_byte "$chk_major" \
                            && part_in_byte "$chk_minor" \
                            && part_in_byte "$chk_patch"; then
                        chk_ver_ok=1
                    fi
                    ;;
            esac
            ;;
    esac
    if [ "$chk_ver_ok" != 1 ]; then
        echo 'Версия в манифесте должна быть major.minor.patch.0,' >&2
        echo 'каждое из трёх чисел от 0 до 255.' >&2
        return 1
    fi
    echo '   ok: версия major.minor.patch.0, числа от 0 до 255.'

    chk_target=$(sed -n \
        's/.*"target"[[:space:]]*:[[:space:]]*"\([^"]*\)".*/\1/p' \
        "$chk_manifest" | tr -d '\r')
    if [ "$chk_target" != 'AXC F 2000 EA' ]; then
        echo 'Цель в манифесте должна быть AXC F 2000 EA.' >&2
        return 1
    fi
    echo '   ok: цель AXC F 2000 EA.'

    chk_fw=$(sed -n \
        's/.*"minfirmware_version": "\([^"]*\)".*/\1/p' \
        "$chk_manifest" | tr -d '\r')
    if [ "$chk_fw" != '26.0.0' ]; then
        echo 'Минимальная прошивка в манифесте должна быть 26.0.0.' >&2
        return 1
    fi
    echo '   ok: минимальная прошивка 26.0.0.'

    chk_image="Image=localhost/${NAME}:${VERSION}"
    if grep -F -x -- "$chk_image" "$chk_quadlet" >/dev/null 2>&1; then
        echo '   ok: строка Image совпадает с версией.'
    else
        echo 'В квадлете нет строки Image=localhost/<имя>:<версия>.' >&2
        return 1
    fi

    chk_exec=$(sed -n 's/^Exec=//p' "$chk_quadlet" | tr -d '\r')
    if [ -z "$chk_exec" ]; then
        echo 'В квадлете нет непустой строки Exec=.' >&2
        return 1
    fi
    case "$chk_exec" in
        *"$chk_base"*|*"$NAME"*)
            echo 'Строка Exec= не должна содержать имя программы.' >&2
            return 1
            ;;
    esac
    echo '   ok: строка Exec= без имени программы.'

    # Поиск без grep: grep -i из Git for Windows аварийно завершается,
    # и ненулевой код возврата пропустил бы секрет.
    chk_text=$(cat "$chk_quadlet" "$chk_manifest" \
        | tr 'ABCDEFGHIJKLMNOPQRSTUVWXYZ' 'abcdefghijklmnopqrstuvwxyz')
    if [ -z "$chk_text" ]; then
        echo 'Не удалось прочитать квадлет и манифест.' >&2
        return 1
    fi
    case $chk_text in
        *password*|*id_rsa*|*.ppk*|*'private key'*)
            echo 'В квадлете или манифесте найден секрет.' >&2
            return 1
            ;;
    esac
    echo '   ok: секретов в квадлете и манифесте нет.'
    return 0
}

case $MODE in
    check|local|remote)
        ;;
    *)
        echo 'Неизвестный режим '"$MODE"'.' >&2
        echo 'Допустимы режимы check, local и remote.' >&2
        exit 1
        ;;
esac

if [ -z "$BINARY" ] || [ -z "$VERSION" ]; then
    usage
    exit 1
fi
if [ -z "$IDENTIFIER" ]; then
    echo 'Не задан IOL_IDENTIFIER (14 цифр).'
    exit 1
fi

need_sdk=0
need_file=0
need_ssh=0
if [ "$MODE" = local ] || [ "$MODE" = remote ]; then
    need_sdk=1
    need_file=1
fi
if [ "$MODE" = remote ]; then
    need_ssh=1
fi
if [ "$DRYRUN" = 1 ]; then
    need_sdk=0
    need_file=0
fi

if [ "$need_file" = 1 ] && [ ! -f "$BINARY" ]; then
    echo 'Не найден бинарник: '"$BINARY"'.' >&2
    exit 1
fi
if [ "$need_sdk" = 1 ]; then
    if [ -z "$SDK" ] || [ ! -d "$SDK" ]; then
        echo 'Не задан IOL_SDK (каталог PLCnext SDK).'
        exit 1
    fi
    if [ ! -d "$LIBS" ]; then
        echo 'В SDK нет каталога sysroots/cortexa53-crypto-pxc-linux/usr/lib.'
        exit 1
    fi
fi
if [ "$need_ssh" = 1 ]; then
    if [ -z "$SSH" ] || [ -z "$SCP" ]; then
        echo 'Не заданы IOL_SSH и IOL_SCP (команды подключения к контроллеру).'
        exit 1
    fi
fi

if [ "$MODE" = local ]; then
    echo 'Режим local ещё не реализован.' >&2
    exit 1
fi

case $WORK in
    ''|/)
        echo 'Недопустимый рабочий каталог IOL_WORK.' >&2
        exit 1
        ;;
esac

rm -rf "$WORK"
mkdir -p "$WORK/app"
write_quadlet

if [ "$MODE" = check ]; then
    write_manifest '000000000000'
    check_package || exit 1
    echo 'Проверка пакета пройдена: '"$WORK/app"'.'
    exit 0
fi

mkdir -p "$OUT"
write_manifest '@IMAGE_ID@'
check_package || exit 1

echo '1. Копирую программу и библиотеки на контроллер'
$SSH "mkdir -p /tmp/${NAME}-meta"
$SCP "$BINARY" "$HOST:/tmp/$NAME"
for remote_lib in ld-linux-aarch64.so.1 libc.so.6 libm.so.6 \
        libstdc++.so.6 libgcc_s.so.1; do
    if [ -f "$LIBS/$remote_lib" ]; then
        $SCP "$LIBS/$remote_lib" "$HOST:/tmp/$remote_lib" >/dev/null
    elif [ "$DRYRUN" != 1 ]; then
        echo '   нет библиотеки: '"$remote_lib"'.'
    fi
done
$SCP "$WORK/app/$NAME.container" \
    "$HOST:/tmp/${NAME}-meta/$NAME.container" >/dev/null
$SCP "$WORK/app/app_info.json" \
    "$HOST:/tmp/${NAME}-meta/app_info.json" >/dev/null

echo '2. Собираю образ и пакет на контроллере'
cat >"$WORK/pack.sh" <<PACK
set -e
rm -rf /tmp/${NAME}-img /tmp/${NAME}-app
mkdir -p /tmp/${NAME}-img/lib /tmp/${NAME}-img/usr/lib \
    /tmp/${NAME}-img/etc
mkdir -p /tmp/${NAME}-app
cp /tmp/$NAME /tmp/${NAME}-img/$NAME
chmod 755 /tmp/${NAME}-img/$NAME
for lib in ld-linux-aarch64.so.1 libc.so.6 libm.so.6 \
        libstdc++.so.6 libgcc_s.so.1; do
    cp /tmp/\$lib /tmp/${NAME}-img/lib/\$lib 2>/dev/null || true
    cp /tmp/\$lib /tmp/${NAME}-img/usr/lib/\$lib 2>/dev/null || true
done
# Загрузчику нужно право исполнения:
# без права исполнения ядро не запустит программу.
chmod 755 /tmp/${NAME}-img/lib/ld-linux-aarch64.so.1 \
    /tmp/${NAME}-img/usr/lib/ld-linux-aarch64.so.1
printf 'nameserver 127.0.0.1\n' > /tmp/${NAME}-img/etc/resolv.conf
tar -cf /tmp/${NAME}-img.tar -C /tmp/${NAME}-img .
podman rmi -f ${NAME}:$VERSION localhost/${NAME}:$VERSION \
    >/dev/null 2>&1 || true
podman import --change 'ENTRYPOINT ["/$NAME"]' \
    /tmp/${NAME}-img.tar ${NAME}:$VERSION >/dev/null 2>&1
podman tag ${NAME}:$VERSION localhost/${NAME}:$VERSION
podman save --format oci-archive \
    -o /tmp/${NAME}-app/${NAME}-oci.tar \
    localhost/${NAME}:$VERSION >/dev/null 2>&1
ID=\$(podman image inspect localhost/${NAME}:$VERSION \
    --format '{{.Id}}' | sed 's/^sha256://' | cut -c1-12)
case "\$ID" in
    ????????????) ;;
    *) echo 'Не удалось получить id образа.' >&2; exit 1 ;;
esac
case "\$ID" in
    *[!0-9a-f]*) echo 'Не удалось получить id образа.' >&2; exit 1 ;;
esac
# Квадлет и манифест подготовлены на сборочной машине.
cp /tmp/${NAME}-meta/${NAME}.container \
    /tmp/${NAME}-app/${NAME}.container
cp /tmp/${NAME}-meta/app_info.json \
    /tmp/${NAME}-app/app_info.json
sed -i "s|@IMAGE_ID@|\${ID}|" \
    /tmp/${NAME}-app/app_info.json
echo '   проверка образа запуском:'
podman run --rm localhost/${NAME}:$VERSION -h 2>&1 | head -3 || true
rm -f /tmp/$NAME.app
mksquashfs /tmp/${NAME}-app /tmp/$NAME.app \
    -comp gzip -b 131072 -noappend >/dev/null 2>&1
ls -la /tmp/$NAME.app
PACK

$SCP "$WORK/pack.sh" "$HOST:/tmp/${NAME}-pack.sh" >/dev/null
$SSH "sh /tmp/${NAME}-pack.sh"
$SCP "$HOST:/tmp/$NAME.app" "$OUT/$NAME-$VERSION.app"

echo '3. Готово: '"$OUT/$NAME-$VERSION.app"
echo '   Установка: WBM → System → App management → Install.'
echo '   Проект на контроллере: '"$PROJECT_DIR"
