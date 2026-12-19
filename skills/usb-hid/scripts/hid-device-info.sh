#!/bin/sh
# hid-device-info.sh — собрать информацию о USB HID устройстве на Linux.
#
# Только чтение: скрипт не меняет настройки, не перезагружает драйверы,
# не пишет в устройство. Используются sysfs, lsusb, udevadm, dmesg (если есть).
#
# Использование:
#   ./hid-device-info.sh 046d:c31c        # поиск по VID:PID
#   ./hid-device-info.sh /dev/hidraw0     # информация по hidraw-узлу
#
# Коды возврата:
#   0 — устройство найдено, информация выведена;
#   1 — устройство/узел не найдены или ошибка чтения;
#   2 — неверные аргументы/использование.
set -eu

PROG="$(basename "$0")"

usage() {
    cat >&2 <<EOF
Usage: $PROG VID:PID | /dev/hidrawN
  VID:PID      идентификатор USB-устройства в hex, например 046d:c31c
  /dev/hidrawN путь к существующему hidraw-узлу
EOF
}

die_usage() {
    echo "ERROR: $*" >&2
    usage
    exit 2
}

die_error() {
    echo "ERROR: $*" >&2
    exit 1
}

is_valid_vid_pid() {
    printf '%s\n' "$1" | grep -Eq '^[0-9A-Fa-f]{4}:[0-9A-Fa-f]{4}$'
}

to_lower() {
    printf '%s' "$1" | tr 'A-F' 'a-f'
}

read_trimmed() {
    tr -d '\r\n' < "$1"
}

# Поиск USB-устройства в sysfs по VID:PID.
find_usb_by_vid_pid() {
    want_vid="$1"
    want_pid="$2"
    for dev in /sys/bus/usb/devices/*; do
        [ -f "$dev/idVendor" ] && [ -f "$dev/idProduct" ] || continue
        dvid="$(to_lower "$(read_trimmed "$dev/idVendor")")"
        dpid="$(to_lower "$(read_trimmed "$dev/idProduct")")"
        if [ "$dvid" = "$want_vid" ] && [ "$dpid" = "$want_pid" ]; then
            printf '%s\n' "$dev"
            return 0
        fi
    done
    return 1
}

# Найти USB-устройство (каталог с idVendor/idProduct), поднимаясь от пути вверх.
find_usb_ancestor() {
    cur="$1"
    while [ -n "$cur" ] && [ "$cur" != "/" ]; do
        if [ -f "$cur/idVendor" ] && [ -f "$cur/idProduct" ]; then
            printf '%s\n' "$cur"
            return 0
        fi
        cur="$(dirname "$cur")"
    done
    return 1
}

# Найти USB-интерфейс (каталог с bInterfaceClass), поднимаясь от пути вверх.
find_iface_ancestor() {
    cur="$1"
    while [ -n "$cur" ] && [ "$cur" != "/" ]; do
        if [ -f "$cur/bInterfaceClass" ]; then
            printf '%s\n' "$cur"
            return 0
        fi
        cur="$(dirname "$cur")"
    done
    return 1
}

# ---------------------------------------------------------------------------
# Разбор аргументов
# ---------------------------------------------------------------------------
[ "$#" -eq 1 ] || die_usage "ожидается ровно один аргумент"

HIDRAW_PATH=""
VID_PID=""

case "$1" in
    /*)
        case "$1" in
            /dev/hidraw[0-9]*) HIDRAW_PATH="$1" ;;
            *) die_usage "ожидается /dev/hidrawN, получено: $1" ;;
        esac
        ;;
    *)
        is_valid_vid_pid "$1" || die_usage "ожидается VID:PID вида 1234:abcd, получено: $1"
        VID_PID="$(to_lower "$1")"
        ;;
esac

# ---------------------------------------------------------------------------
# Определение sysfs-путей
# ---------------------------------------------------------------------------
HIDRAW_NAME=""
HIDRAW_SYSFS=""
USB_SYSFS=""
USB_IFACE_SYSFS=""

if [ -n "$HIDRAW_PATH" ]; then
    [ -e "$HIDRAW_PATH" ] || die_error "узел не найден: $HIDRAW_PATH"
    HIDRAW_NAME="$(basename "$HIDRAW_PATH")"
    HIDRAW_SYSFS="/sys/class/hidraw/$HIDRAW_NAME"
    [ -d "$HIDRAW_SYSFS" ] || die_error "нет sysfs-каталога $HIDRAW_SYSFS"

    HID_DEV_REAL="$(readlink -f "$HIDRAW_SYSFS/device" 2>/dev/null || true)"
    [ -n "$HID_DEV_REAL" ] || die_error "не удалось разрешить $HIDRAW_SYSFS/device"

    USB_IFACE_SYSFS="$(find_iface_ancestor "$HID_DEV_REAL" || true)"
    USB_SYSFS="$(find_usb_ancestor "$HID_DEV_REAL" || true)"
    [ -n "$USB_SYSFS" ] || die_error "не удалось найти USB-устройство для $HIDRAW_PATH"

    if [ -z "$VID_PID" ]; then
        VID_PID="$(to_lower "$(read_trimmed "$USB_SYSFS/idVendor")"):$(to_lower "$(read_trimmed "$USB_SYSFS/idProduct")")"
    fi
else
    usb_vid="${VID_PID%%:*}"
    usb_pid="${VID_PID#*:}"
    USB_SYSFS="$(find_usb_by_vid_pid "$usb_vid" "$usb_pid" || true)"
    [ -n "$USB_SYSFS" ] || die_error "USB-устройство $VID_PID не найдено в sysfs"

    # Ищем hidraw-узел, принадлежащий этому USB-устройству.
    if [ -d /sys/class/hidraw ]; then
        for hr in /sys/class/hidraw/hidraw*; do
            [ -e "$hr" ] || continue
            hr_real="$(readlink -f "$hr/device" 2>/dev/null || true)"
            [ -n "$hr_real" ] || continue
            usb_anc="$(find_usb_ancestor "$hr_real" || true)"
            [ "$usb_anc" = "$USB_SYSFS" ] || continue
            HIDRAW_NAME="$(basename "$hr")"
            HIDRAW_SYSFS="$hr"
            HIDRAW_PATH="/dev/$HIDRAW_NAME"
            USB_IFACE_SYSFS="$(find_iface_ancestor "$hr_real" || true)"
            break
        done
    fi
fi

# ---------------------------------------------------------------------------
# Вывод сводки
# ---------------------------------------------------------------------------
echo "=== HID device info ==="
echo "VID:PID: $VID_PID"
echo "USB sysfs: $USB_SYSFS"

echo "lsusb:"
if command -v lsusb >/dev/null 2>&1; then
    lsusb -d "$VID_PID" 2>/dev/null | sed 's/^/  /' || echo "  (устройство не найдено)"
else
    echo "  (lsusb не установлен)"
fi

echo "lsusb -v -d $VID_PID:"
if command -v lsusb >/dev/null 2>&1; then
    lsusb -v -d "$VID_PID" 2>/dev/null | sed 's/^/  /' || echo "  (нет данных)"
else
    echo "  (lsusb не установлен)"
fi

echo "sysfs:"
echo "  device: $USB_SYSFS"
for f in idVendor idProduct bcdDevice speed bConfigurationValue manufacturer product serial; do
    if [ -r "$USB_SYSFS/$f" ]; then
        echo "  $f: $(read_trimmed "$USB_SYSFS/$f")"
    fi
done

# Все интерфейсы устройства: class/subclass/protocol/endpoints.
echo "interfaces:"
for iface in "$USB_SYSFS"/*:*; do
    [ -d "$iface" ] || continue
    [ -r "$iface/bInterfaceClass" ] || continue
    echo "  $(basename "$iface"): class=$(read_trimmed "$iface/bInterfaceClass") sub=$(read_trimmed "$iface/bInterfaceSubClass" 2>/dev/null || echo '?') proto=$(read_trimmed "$iface/bInterfaceProtocol" 2>/dev/null || echo '?') endpoints=$(read_trimmed "$iface/bNumEndpoints" 2>/dev/null || echo '?')"
done

if [ -n "$USB_IFACE_SYSFS" ] && [ -r "$USB_IFACE_SYSFS/bInterfaceClass" ]; then
    echo "HID interface: $USB_IFACE_SYSFS"
    echo "  bInterfaceClass:    $(read_trimmed "$USB_IFACE_SYSFS/bInterfaceClass")"
    [ -r "$USB_IFACE_SYSFS/bInterfaceSubClass" ] && echo "  bInterfaceSubClass: $(read_trimmed "$USB_IFACE_SYSFS/bInterfaceSubClass")"
    [ -r "$USB_IFACE_SYSFS/bInterfaceProtocol" ] && echo "  bInterfaceProtocol: $(read_trimmed "$USB_IFACE_SYSFS/bInterfaceProtocol")"
    [ -r "$USB_IFACE_SYSFS/bNumEndpoints" ] && echo "  bNumEndpoints:      $(read_trimmed "$USB_IFACE_SYSFS/bNumEndpoints")"
    if [ -e "$USB_IFACE_SYSFS/driver" ]; then
        echo "  driver: $(readlink -f "$USB_IFACE_SYSFS/driver" 2>/dev/null || echo '?')"
    else
        echo "  driver: (не привязан)"
    fi
    if [ -r "$USB_IFACE_SYSFS/report_descriptor" ]; then
        desc_bytes="$(wc -c < "$USB_IFACE_SYSFS/report_descriptor" | tr -d ' ')"
        echo "  report_descriptor ($desc_bytes байт):"
        od -An -tx1 -v "$USB_IFACE_SYSFS/report_descriptor" | sed 's/^/    /'
    fi
fi

echo "hidraw:"
if [ -n "$HIDRAW_PATH" ]; then
    echo "  $HIDRAW_PATH (sysfs: $HIDRAW_SYSFS)"
    [ -r "$HIDRAW_SYSFS/dev" ] && echo "  dev: $(read_trimmed "$HIDRAW_SYSFS/dev")"
else
    found=0
    if [ -d /sys/class/hidraw ]; then
        for hr in /sys/class/hidraw/hidraw*; do
            [ -e "$hr" ] || continue
            hr_real="$(readlink -f "$hr/device" 2>/dev/null || true)"
            [ -n "$hr_real" ] || continue
            usb_anc="$(find_usb_ancestor "$hr_real" || true)"
            if [ "$usb_anc" = "$USB_SYSFS" ]; then
                echo "  /dev/$(basename "$hr")"
                found=1
            fi
        done
    fi
    [ "$found" -eq 1 ] || echo "  (hidraw-узел не найден: usbhid не привязан или нет HID-интерфейса)"
fi

echo "udevadm:"
if command -v udevadm >/dev/null 2>&1; then
    if [ -n "$HIDRAW_PATH" ] && [ -e "$HIDRAW_PATH" ]; then
        udevadm info --query=all --name="$HIDRAW_PATH" 2>/dev/null | sed 's/^/  /' || true
    else
        udevadm info --query=all --path="$USB_SYSFS" 2>/dev/null | sed 's/^/  /' || true
    fi
else
    echo "  (udevadm не установлен)"
fi

echo "dmesg (фрагмент по устройству):"
if command -v dmesg >/dev/null 2>&1; then
    # Без root dmesg может быть недоступен — это не ошибка скрипта.
    dmesg_out="$(dmesg 2>/dev/null || true)"
    if [ -n "$dmesg_out" ]; then
        printf '%s\n' "$dmesg_out" | grep -iE 'usb|hid' | grep -i "$VID_PID" | tail -n 20 | sed 's/^/  /' || \
            echo "  (подходящих строк нет)"
    else
        echo "  (dmesg недоступен без root)"
    fi
else
    echo "  (dmesg не установлен)"
fi

exit 0
