#!/bin/sh
# Упаковка управляющей программы ptusa_main в пакет приложения (*.app).
#
# Один упаковщик и три режима (переменная IOL_MODE, по умолчанию remote):
#   check  - квадлет, манифест и проверки, без контроллера и SDK;
#   local  - образ и пакет на Linux: SDK, tar, sha256sum,
#            mksquashfs; SSH не нужен;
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
# В режиме local значение IOL_DRYRUN=1 завершает сценарий с ошибкой.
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
# Имя подставляется в quadlet, манифест и удалённые команды без
# экранирования, поэтому разрешён только безопасный набор символов.
case $NAME in
    [!A-Za-z0-9]*|*[!A-Za-z0-9._-]*)
        echo 'Недопустимое имя приложения IOL_NAME: первый символ -' >&2
        echo 'латиница или цифра, далее также «.», «-», «_».' >&2
        exit 1
        ;;
esac
IDENTIFIER=${IOL_IDENTIFIER:-10000000000001}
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
# SDK и файл resolv.conf. Копирование идёт по содержимому ссылок.
# Библиотека ищется в lib, затем в usr/lib. Все пять обязательны.
# Режим local вызывает prepare_image.
# Режим remote собирает корень образа на контроллере и функцию не вызывает.
prepare_image() {
    image_dir=$1
    image_root=$SDK/sysroots/cortexa53-crypto-pxc-linux
    mkdir -p "$image_dir/lib" "$image_dir/usr/lib" "$image_dir/etc"
    cp -L "$BINARY" "$image_dir/$NAME"
    for image_lib in ld-linux-aarch64.so.1 libc.so.6 libm.so.6 \
            libstdc++.so.6 libgcc_s.so.1; do
        image_found=
        for image_base in "$image_root/lib" "$image_root/usr/lib"; do
            if [ -f "$image_base/$image_lib" ]; then
                image_found=$image_base/$image_lib
                break
            fi
        done
        if [ -z "$image_found" ]; then
            echo 'Не найдена библиотека '"$image_lib"'.' >&2
            exit 1
        fi
        cp -L "$image_found" "$image_dir/lib/$image_lib"
        cp -L "$image_found" "$image_dir/usr/lib/$image_lib"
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
        echo 'ACF_CHECK_FAIL_IDENTIFIER' >&2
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

    # Ключ "id" не совпадает с "identifier": после id стоит кавычка.
    # В режиме remote до сборки допустима метка @IMAGE_ID@.
    chk_id=$(sed -n \
        's/.*"id"[[:space:]]*:[[:space:]]*"\([^"]*\)".*/\1/p' \
        "$chk_manifest" | tr -d '\r')
    case $chk_id in
        ''|*'
'*)
            echo 'Поле id в манифесте должно состоять' >&2
            echo 'из 12 шестнадцатеричных цифр.' >&2
            return 1
            ;;
    esac
    if [ "$MODE" = remote ] && [ "$chk_id" = '@IMAGE_ID@' ]; then
        echo '   ok: поле id заполнится на контроллере.'
    else
        chk_id_hex=0
        case $chk_id in
            ????????????)
                case $chk_id in
                    *[!0-9a-f]*)
                        ;;
                    *)
                        chk_id_hex=1
                        ;;
                esac
                ;;
        esac
        if [ "$chk_id_hex" != 1 ]; then
            echo 'Поле id в манифесте должно состоять' >&2
            echo 'из 12 шестнадцатеричных цифр.' >&2
            return 1
        fi
        echo '   ok: поле id образа.'
    fi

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
            echo 'ACF_CHECK_FAIL_SECRET' >&2
            return 1
            ;;
    esac
    echo '   ok: секретов в квадлете и манифесте нет.'
    echo 'ACF_CHECK_OK'
    return 0
}

# Завершает сценарий, если команда отсутствует в PATH.
require_tool() {
    req_name=$1
    req_pkg=$2
    if command -v "$req_name" >/dev/null 2>&1; then
        return 0
    fi
    echo 'Не найдена команда '"$req_name"' (пакет '"$req_pkg"').' >&2
    exit 1
}

# Пишет дайджест SHA-256 файла в переменную sha_digest.
# Сбой sha256sum или чужой формат завершают сценарий.
read_sha256() {
    sha_src=$1
    sha256sum "$sha_src" >"$WORK/oci/sha.tmp"
    sha_digest=$(cut -d' ' -f1 <"$WORK/oci/sha.tmp")
    case $sha_digest in
        ''|*[!0-9a-f]*)
            echo 'Не удалось получить дайджест SHA-256.' >&2
            exit 1
            ;;
    esac
    sha_len=$(printf '%s' "$sha_digest" | wc -c)
    sha_len=$(printf '%s' "$sha_len" | tr -d '[:space:]')
    if [ "$sha_len" != 64 ]; then
        echo 'Не удалось получить дайджест SHA-256.' >&2
        exit 1
    fi
}

# Пишет размер файла в байтах в переменную file_size.
read_size() {
    size_src=$1
    file_size=$(wc -c <"$size_src")
    file_size=$(printf '%s' "$file_size" | tr -d '[:space:]')
    case $file_size in
        ''|*[!0-9]*)
            echo 'Не удалось получить размер файла.' >&2
            exit 1
            ;;
    esac
}

# Собирает образ OCI и пакет приложения на Linux.
build_local_package() {
    echo '1. Собираю образ локально'
    mkdir -p "$WORK/image" "$WORK/oci/layout/blobs/sha256"
    prepare_image "$WORK/image"
    chmod 755 "$WORK/image/$NAME"
    for image_lib in ld-linux-aarch64.so.1 libc.so.6 libm.so.6 \
            libstdc++.so.6 libgcc_s.so.1; do
        for image_sub in lib usr/lib; do
            image_path=$WORK/image/$image_sub/$image_lib
            if [ ! -f "$image_path" ]; then
                continue
            fi
            if [ "$image_lib" = ld-linux-aarch64.so.1 ]; then
                chmod 755 "$image_path"
            else
                chmod 644 "$image_path"
            fi
        done
    done
    tar --owner=0 --group=0 --numeric-owner \
        -cf "$WORK/oci/layer.tar" -C "$WORK/image" .
    read_sha256 "$WORK/oci/layer.tar"
    oci_layer_digest=$sha_digest
    read_size "$WORK/oci/layer.tar"
    oci_layer_size=$file_size
    cat >"$WORK/oci/config.json" <<EOF
{
  "architecture": "arm64",
  "os": "linux",
  "config": {
    "Entrypoint": [ "/$NAME" ]
  },
  "rootfs": {
    "type": "layers",
    "diff_ids": [ "sha256:$oci_layer_digest" ]
  },
  "history": [
    { "created_by": "mkapp-pac.sh" }
  ]
}
EOF
    read_sha256 "$WORK/oci/config.json"
    oci_config_digest=$sha_digest
    read_size "$WORK/oci/config.json"
    oci_config_size=$file_size
    cat >"$WORK/oci/manifest.json" <<EOF
{
  "schemaVersion": 2,
  "mediaType": "application/vnd.oci.image.manifest.v1+json",
  "config": {
    "mediaType": "application/vnd.oci.image.config.v1+json",
    "digest": "sha256:$oci_config_digest",
    "size": $oci_config_size
  },
  "layers": [
    {
      "mediaType": "application/vnd.oci.image.layer.v1.tar",
      "digest": "sha256:$oci_layer_digest",
      "size": $oci_layer_size
    }
  ]
}
EOF
    read_sha256 "$WORK/oci/manifest.json"
    oci_manifest_digest=$sha_digest
    read_size "$WORK/oci/manifest.json"
    oci_manifest_size=$file_size
    cat >"$WORK/oci/layout/index.json" <<EOF
{
  "schemaVersion": 2,
  "manifests": [
    {
      "mediaType": "application/vnd.oci.image.manifest.v1+json",
      "digest": "sha256:$oci_manifest_digest",
      "size": $oci_manifest_size,
      "annotations": {
        "org.opencontainers.image.ref.name": "localhost/$NAME:$VERSION"
      }
    }
  ]
}
EOF
    printf '%s\n' '{"imageLayoutVersion":"1.0.0"}' \
        >"$WORK/oci/layout/oci-layout"
    cp "$WORK/oci/layer.tar" \
        "$WORK/oci/layout/blobs/sha256/$oci_layer_digest"
    cp "$WORK/oci/config.json" \
        "$WORK/oci/layout/blobs/sha256/$oci_config_digest"
    cp "$WORK/oci/manifest.json" \
        "$WORK/oci/layout/blobs/sha256/$oci_manifest_digest"
    # Каталог layout отделён от временных json и layer.tar,
    # поэтому в архиве только oci-layout, index.json и blobs.
    oci_tar_out=$WORK/app/$NAME-oci.tar
    case $oci_tar_out in
        /*)
            ;;
        *)
            oci_tar_out=$(pwd)/$oci_tar_out
            ;;
    esac
    (
        cd "$WORK/oci/layout"
        tar --owner=0 --group=0 --numeric-owner \
            -cf "$oci_tar_out" oci-layout index.json blobs
    )
    oci_image_id=$(printf '%s' "$oci_config_digest" | cut -c1-12)
    write_manifest "$oci_image_id"
    check_package || exit 1
    echo '2. Пакую squashfs'
    mkdir -p "$OUT"
    rm -f "$OUT/$NAME-$VERSION.app"
    mksquashfs "$WORK/app" "$OUT/$NAME-$VERSION.app" \
        -comp gzip -b 131072 -noappend -all-root >/dev/null
    echo '3. Готово: '"$OUT/$NAME-$VERSION.app"
    echo '   Установка: WBM → System → App management → Install.'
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
    echo 'Пустой идентификатор приложения: задайте IOL_IDENTIFIER (14 цифр).'
    exit 1
fi

# Сообщение о Linux раньше проверки SDK: на Windows причина одна.
if [ "$MODE" = local ]; then
    if [ "$DRYRUN" = 1 ]; then
        echo 'Сухой прогон в режиме local не поддерживается:' \
            'для проверки без сборки нужен IOL_MODE=check.' >&2
        exit 1
    fi
    host_os=$(uname -s)
    if [ "$host_os" != Linux ]; then
        echo 'Режим local требует Linux (tar, mksquashfs, права POSIX).' >&2
        exit 1
    fi
    require_tool tar tar
    require_tool sha256sum coreutils
    require_tool mksquashfs squashfs-tools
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
    if [ "$MODE" = local ]; then
        sdk_lib=$SDK/sysroots/cortexa53-crypto-pxc-linux/lib
        sdk_usr=$SDK/sysroots/cortexa53-crypto-pxc-linux/usr/lib
        if [ ! -d "$sdk_lib" ] && [ ! -d "$sdk_usr" ]; then
            echo 'В SDK нет каталога lib и каталога usr/lib в sysroot.' >&2
            exit 1
        fi
    elif [ ! -d "$LIBS" ]; then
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

case $WORK in
    ''|/)
        echo 'Недопустимый рабочий каталог IOL_WORK.' >&2
        exit 1
        ;;
esac
# rm -rf от значений «.» или «..» удалил бы каталог проекта или его
# предка, поэтому путь проверяется в физическом виде.
work_abs=$(realpath -m -- "$WORK" 2>/dev/null) || work_abs=
case $work_abs in
    ''|/)
        echo 'Не удаётся разрешить путь IOL_WORK.' >&2
        exit 1
        ;;
esac
case $(pwd -P)/ in
    "$work_abs"/*)
        echo 'IOL_WORK указывает на каталог проекта или его предка.' >&2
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

if [ "$MODE" = local ]; then
    build_local_package
    exit 0
fi

mkdir -p "$OUT"
write_manifest '@IMAGE_ID@'
check_package || exit 1

# $SSH и $SCP — целые командные строки: внутри них допустимы
# кавычки и пути с пробелами, поэтому раскрытие идёт через
# eval. Символы $ и ` в самих строках также раскрываются.
xssh() {
    eval "$SSH \"\$1\""
}
xscp() {
    eval "$SCP \"\$1\" \"\$2\""
}

# При сбое podman, mksquashfs, SSH или прерывании временные файлы
# остались бы на контроллере, поэтому очистка выполняется при
# любом выходе из скрипта.
cleanup_remote() {
    xssh "rm -rf /tmp/${NAME}-img /tmp/${NAME}-img.tar /tmp/${NAME}-app /tmp/${NAME}-meta /tmp/${NAME}-pack.sh /tmp/$NAME /tmp/$NAME.app" >/dev/null 2>&1
}
trap 'cleanup_remote' EXIT

echo '1. Копирую программу и библиотеки на контроллер'
# Остатки прошлой сборки удаляются до копирования файлов.
xssh "rm -rf /tmp/${NAME}-img /tmp/${NAME}-img.tar /tmp/${NAME}-app /tmp/${NAME}-meta /tmp/${NAME}-pack.sh /tmp/$NAME /tmp/$NAME.app"
xssh "mkdir -p /tmp/${NAME}-meta"
xscp "$BINARY" "$HOST:/tmp/$NAME"
for remote_lib in ld-linux-aarch64.so.1 libc.so.6 libm.so.6 \
        libstdc++.so.6 libgcc_s.so.1; do
    remote_path=
    for remote_base in \
            "$SDK/sysroots/cortexa53-crypto-pxc-linux/lib" "$LIBS"; do
        if [ -f "$remote_base/$remote_lib" ]; then
            remote_path=$remote_base/$remote_lib
            break
        fi
    done
    if [ -z "$remote_path" ]; then
        if [ "$DRYRUN" = 1 ]; then
            continue
        fi
        echo '   нет библиотеки: '"$remote_lib"'.' >&2
        exit 1
    fi
    xscp "$remote_path" "$HOST:/tmp/$remote_lib" >/dev/null
done
xscp "$WORK/app/$NAME.container" \
    "$HOST:/tmp/${NAME}-meta/$NAME.container" >/dev/null
xscp "$WORK/app/app_info.json" \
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
    cp /tmp/\$lib /tmp/${NAME}-img/lib/\$lib
    cp /tmp/\$lib /tmp/${NAME}-img/usr/lib/\$lib
done
# Загрузчику нужно право исполнения:
# без права исполнения ядро не запустит программу.
chmod 755 /tmp/${NAME}-img/lib/ld-linux-aarch64.so.1 \
    /tmp/${NAME}-img/usr/lib/ld-linux-aarch64.so.1
printf 'nameserver 127.0.0.1\n' > /tmp/${NAME}-img/etc/resolv.conf
tar -cf /tmp/${NAME}-img.tar -C /tmp/${NAME}-img .
# Образы прошлых версий приложения удаляются, кроме занятых
# контейнерами: установленное приложение не должно потерять образ.
OLD_IMAGES=\$(podman images --filter reference="localhost/${NAME}" \
    --format '{{.Id}}' 2>/dev/null || true)
for OLD_IMAGE in \$OLD_IMAGES; do
    OLD_USED=\$(podman ps -a --filter ancestor="\$OLD_IMAGE" \
        --format '{{.Id}}' 2>/dev/null || true)
    if [ -z "\$OLD_USED" ]; then
        echo '   удаляю образ '\$OLD_IMAGE
        podman rmi -f "\$OLD_IMAGE" >/dev/null 2>&1 || true
    else
        echo '   образ '\$OLD_IMAGE' занят контейнером, оставлен'
    fi
done
podman image prune -f >/dev/null 2>&1 || true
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
if grep -q '@IMAGE_ID@' /tmp/${NAME}-app/app_info.json; then
    echo 'В манифесте осталась метка id образа.' >&2
    exit 1
fi
if ! grep -q "\"id\": \"\${ID}\"" /tmp/${NAME}-app/app_info.json; then
    echo 'Поле id в манифесте не заполнено.' >&2
    exit 1
fi
echo '   проверка образа запуском:'
run_out=\$(podman run --rm localhost/${NAME}:$VERSION -h 2>&1)
printf '%s\n' "\$run_out" | head -3
rm -f /tmp/$NAME.app
mksquashfs /tmp/${NAME}-app /tmp/$NAME.app \
    -comp gzip -b 131072 -noappend >/dev/null 2>&1
ls -la /tmp/$NAME.app
PACK

xscp "$WORK/pack.sh" "$HOST:/tmp/${NAME}-pack.sh" >/dev/null
xssh "sh /tmp/${NAME}-pack.sh"
xscp "$HOST:/tmp/$NAME.app" "$OUT/$NAME-$VERSION.app"
# После переноса пакета на сборочной машине остатков не остаётся.
xssh "rm -rf /tmp/${NAME}-img /tmp/${NAME}-img.tar /tmp/${NAME}-app /tmp/${NAME}-meta /tmp/${NAME}-pack.sh /tmp/$NAME /tmp/$NAME.app"

echo '3. Готово: '"$OUT/$NAME-$VERSION.app"
echo '   Установка: WBM → System → App management → Install.'
echo '   Проект на контроллере: '"$PROJECT_DIR"
