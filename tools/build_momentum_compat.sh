#!/usr/bin/env bash

set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "$0")" && pwd)"
PROJECT_ROOT="$(cd "$SCRIPT_DIR/.." && pwd)"

FW_TAG="${MOMENTUM_FW_TAG:-mntm-009}"
FW_ROOT="${MOMENTUM_FW_ROOT:-/tmp/Momentum-Firmware-$FW_TAG}"
APP_ID="word_memo"
APP_SRC="applications_user/$APP_ID"

SUBMODULES=(
    "assets/protobuf"
    "lib/heatshrink"
    "lib/libusb_stm32"
    "lib/mbedtls"
    "lib/microtar"
    "lib/mlib"
    "lib/nanopb"
    "lib/stm32wb_copro"
    "lib/FreeRTOS-Kernel"
    "lib/uzlib"
    "lib/stm32wb_cmsis"
    "lib/stm32wb_hal"
)

GITDIR_MODULES=(
    "assets/protobuf:assets/protobuf"
    "lib/heatshrink:lib/heatshrink"
    "lib/libusb_stm32:lib/libusb_stm32"
    "lib/mbedtls:lib/mbedtls"
    "lib/microtar:lib/microtar"
    "lib/mlib:lib/mlib"
    "lib/nanopb:lib/nanopb"
    "lib/stm32wb_copro:lib/stm32wb_copro"
    "lib/FreeRTOS-Kernel:lib/FreeRTOS-Kernel"
    "lib/uzlib:lib/uzlib"
    "lib/st_cmsis_device_wb:lib/stm32wb_cmsis"
    "lib/stm32wbxx_hal_driver:lib/stm32wb_hal"
)

if [[ ! -d "$FW_ROOT/.git" ]]; then
    git clone --depth 1 --branch "$FW_TAG" \
        https://github.com/Next-Flip/Momentum-Firmware.git "$FW_ROOT"
fi

mkdir -p "$FW_ROOT/$APP_SRC"

rsync -a --delete \
    --exclude '.git' \
    --exclude '__pycache__' \
    --exclude '.venv-ufbt' \
    --exclude '.vscode' \
    --exclude 'dist' \
    --exclude '.DS_Store' \
    "$PROJECT_ROOT/" "$FW_ROOT/$APP_SRC/"

git -C "$FW_ROOT" submodule update --init "${SUBMODULES[@]}"

for entry in "${GITDIR_MODULES[@]}"; do
    gitdir_name="${entry%%:*}"
    worktree_name="${entry#*:}"
    git --git-dir="$FW_ROOT/.git/modules/$gitdir_name" \
        --work-tree="$FW_ROOT/$worktree_name" \
        checkout -f HEAD >/dev/null
done

(
    cd "$FW_ROOT"
    FBT_NO_SYNC=1 ./fbt build APPSRC="$APP_SRC"
)

mkdir -p "$PROJECT_ROOT/dist/$FW_TAG/debug"
cp "$FW_ROOT/build/f7-firmware-C/.extapps/$APP_ID.fap" \
    "$PROJECT_ROOT/dist/$FW_TAG/$APP_ID.fap"
cp "$FW_ROOT/build/f7-firmware-C/.extapps/${APP_ID}_d.elf" \
    "$PROJECT_ROOT/dist/$FW_TAG/debug/${APP_ID}_d.elf"

if [[ "${1:-}" == "launch" ]]; then
    (
        cd "$FW_ROOT"
        FBT_NO_SYNC=1 ./fbt launch APPSRC="$APP_SRC"
    )
fi

echo "Built compatible artifact at: $PROJECT_ROOT/dist/$FW_TAG/$APP_ID.fap"
