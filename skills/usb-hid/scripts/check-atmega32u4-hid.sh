#!/bin/sh
# check-atmega32u4-hid.sh — диагностика ATmega32U4 (native USB 2.0 full-speed)
# и HID-интерфейсов на Linux.
#
# ATmega32U4 имеет встроенный USB 2.0 full-speed device-контроллер
# (12 Мбит/с) и DPRAM 1 КБ. Для HID-устройства на ATmega32U4 в sysfs:
#   speed=12 (full-speed), bInterfaceClass=03 (HID), bcdUSB 0x0200.
# Это отличается от:
#   - V-USB / ATmega328PB: low-speed speed=1.5, bcdUSB 1.10, wMaxPacketSize <= 8;
#   - USB-UART моста (CH340/FT232/CP210x/PL2303): vendor-specific класс,
#     /dev/ttyUSB*, это НЕ HID.
#
# Только чтение: скрипт не загружает модули, не запускает udevadm trigger,
# не пишет в sysfs и не меняет настройки системы.
#
# Использование:
#   ./check-atmega32u4-hid.sh              # сканировать все USB-устройства
#   ./check-atmega32u4-hid.sh 2341:8036    # только указанный VID:PID
#
# Коды возврата:
#   0 — найден HID-интерфейс (bInterfaceClass=03), желательно speed=12 (native FS);
#   1 — HID не найден / только USB-UART мост / только low-speed (V-USB) / нет устройства;
#   2 — неверное использование/аргументы.
set -eu

PROG="$(basename "$0")"

usage() {
    cat >&2 <<EOF
Usage: $PROG [VID:PID]
  без аргумента  сканировать все USB-устройства (sysfs, lsusb, hidraw, dmesg)
  VID:PID        фильтр по идентификатору USB-устройства, например 2341:8036

Скрипт только читает информацию (sysfs, lsusb, udevadm, dmesg).
EOF
}

die_usage() {
    echo "ERROR: $*" >&2
    usage
    exit 2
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

# Подсказка по типовым VID/PID плат на ATmega32U4 (не гарантия; проверять lsusb -v).
print_known_boards() {
    cat <<'EOF'
  Типовые VID/PID плат/загрузчиков ATmega32U4 (проверять lsusb -v; ревизии и клоны бывают разными):
    2341:8036  Arduino Leonardo (загрузчик/скетч — сверять)
    2341:8037  Arduino Leonardo (скетч/загрузчик — сверять)
    2341:8035  Arduino Micro
    2341:0036  Arduino (загрузчик Caterina/Leonardo — сверять)
    1b4f:9203  Pro Micro 3.3V/8MHz (SparkFun/клоны — сверять)
    1b4f:9204  Pro Micro 3.3V/8MHz (SparkFun/клоны — сверять)
    1b4f:9205  Pro Micro 5V/16MHz (SparkFun/клоны — сверять)
    1b4f:9206  Pro Micro 5V/16MHz (SparkFun/клоны — сверять)
    16c0:0483  Teensy 2.0 (сверять)
    16c0:0485  Teensy 2.0 (сверять)
  Загрузчик Caterina после двойного сброса — CDC ACM (/dev/ttyACM*), не HID.
EOF
}

# ---------------------------------------------------------------------------
# Разбор аргументов
# ---------------------------------------------------------------------------
FILTER=""
if [ "$#" -gt 1 ]; then
    die_usage "ожидается не более одного аргумента"
fi
if [ "$#" -eq 1 ]; then
    is_valid_vid_pid "$1" || die_usage "ожидается VID:PID вида 1234:abcd, получено: $1"
    FILTER="$(to_lower "$1")"
fi

echo "=== ATmega32U4 / native USB full-speed HID ==="
echo "Напоминание: ATmega32U4 имеет встроенный USB 2.0 full-speed (12 Мбит/с)."
echo "  - HID: bInterfaceClass=03 и speed=12 (full-speed);"
echo "  - V-USB / ATmega328PB: low-speed speed=1.5, wMaxPacketSize <= 8;"
echo "  - USB-UART мост (CH340/FT232/CP210x/PL2303): vendor-specific, /dev/ttyUSB*, НЕ HID."
if [ -n "$FILTER" ]; then
    echo "Фильтр VID:PID: $FILTER"
fi
echo

found_any=0
found_hid=0
found_lowspeed_hid=0
found_fullspeed_hid=0
found_uart_bridge=0
found_usb_device=0
found_hidraw=0

# ---------------------------------------------------------------------------
# 1. lsusb (если установлен)
# ---------------------------------------------------------------------------
echo "--- 1. lsusb ---"
if command -v lsusb >/dev/null 2>&1; then
    if [ -n "$FILTER" ]; then
        lsusb_out="$(lsusb -d "$FILTER" 2>/dev/null || true)"
        if [ -n "$lsusb_out" ]; then
            printf '%s\n' "$lsusb_out" | sed 's/^/  /'
        else
            echo "  (устройство $FILTER не найдено в lsusb)"
        fi
    else
        lsusb_out="$(lsusb 2>/dev/null || true)"
        if [ -n "$lsusb_out" ]; then
            printf '%s\n' "$lsusb_out" | sed 's/^/  /'
        else
            echo "  (lsusb не вернул устройств)"
        fi
    fi
else
    echo "  (lsusb не установлен)"
fi
echo

# ---------------------------------------------------------------------------
# 2. sysfs: /sys/bus/usb/devices/*
# ---------------------------------------------------------------------------
echo "--- 2. sysfs: USB-устройства и интерфейсы ---"
for dev in /sys/bus/usb/devices/*; do
    [ -d "$dev" ] || continue
    [ -f "$dev/idVendor" ] && [ -f "$dev/idProduct" ] || continue

    dvid="$(to_lower "$(read_trimmed "$dev/idVendor")")"
    dpid="$(to_lower "$(read_trimmed "$dev/idProduct")")"
    vidpid="$dvid:$dpid"

    if [ -n "$FILTER" ] && [ "$vidpid" != "$FILTER" ]; then
        continue
    fi

    found_any=1
    found_usb_device=1

    dmanuf=""
    dproduct=""
    dserial=""
    dspeed=""
    dbclass=""
    [ -r "$dev/manufacturer" ] && dmanuf="$(read_trimmed "$dev/manufacturer")"
    [ -r "$dev/product" ] && dproduct="$(read_trimmed "$dev/product")"
    [ -r "$dev/serial" ] && dserial="$(read_trimmed "$dev/serial")"
    [ -r "$dev/speed" ] && dspeed="$(read_trimmed "$dev/speed")"
    [ -r "$dev/bDeviceClass" ] && dbclass="$(read_trimmed "$dev/bDeviceClass")"

    echo "Устройство $dev ($vidpid)"
    echo "  manufacturer: ${dmanuf:-(нет)}"
    echo "  product:      ${dproduct:-(нет)}"
    echo "  serial:       ${dserial:-(нет)}"
    echo "  speed:        ${dspeed:-(нет)}"
    echo "  bDeviceClass: ${dbclass:-(нет)}"

    case "$vidpid" in
        2341:8036|2341:8037|2341:8035|2341:0036|\
        1b4f:9203|1b4f:9204|1b4f:9205|1b4f:9206|\
        16c0:0483|16c0:0485)
            echo "  [i] Похоже на ATmega32U4 (типовой VID/PID; проверять lsusb -v)"
            ;;
    esac

    if [ "$dspeed" = "1.5" ]; then
        echo "  [i] speed=1.5 -> low-speed (возможный V-USB/ATmega328PB)"
    elif [ "$dspeed" = "12" ]; then
        echo "  [i] speed=12 -> full-speed (native USB, возможный ATmega32U4)"
    fi

    for iface in "$dev"/*:*; do
        [ -d "$iface" ] || continue
        [ -r "$iface/bInterfaceClass" ] || continue

        icls="$(read_trimmed "$iface/bInterfaceClass")"
        isub=""
        iproto=""
        inumep=""
        [ -r "$iface/bInterfaceSubClass" ] && isub="$(read_trimmed "$iface/bInterfaceSubClass")"
        [ -r "$iface/bInterfaceProtocol" ] && iproto="$(read_trimmed "$iface/bInterfaceProtocol")"
        [ -r "$iface/bNumEndpoints" ] && inumep="$(read_trimmed "$iface/bNumEndpoints")"

        drv="(не привязан)"
        if [ -e "$iface/driver" ]; then
            drv="$(basename "$(readlink -f "$iface/driver" 2>/dev/null || echo '?')")"
        fi

        echo "  Интерфейс $(basename "$iface"):"
        echo "    bInterfaceClass:    $icls"
        echo "    bInterfaceSubClass: ${isub:-(нет)}"
        echo "    bInterfaceProtocol: ${iproto:-(нет)}"
        echo "    bNumEndpoints:      ${inumep:-(нет)}"
        echo "    driver:             $drv"

        if [ "$icls" = "03" ]; then
            found_hid=1
            echo "    [i] bInterfaceClass=03 -> HID"
            if [ "$dspeed" = "1.5" ]; then
                found_lowspeed_hid=1
                echo "    [i] low-speed HID -> V-USB/ATmega328PB, не ATmega32U4"
            elif [ "$dspeed" = "12" ]; then
                found_fullspeed_hid=1
                echo "    [i] full-speed HID -> native USB (возможный ATmega32U4)"
            fi
        fi

        case "$drv" in
            ch341|ftdi_sio|cp210x|pl2303)
                found_uart_bridge=1
                echo "    [!] Драйвер $drv -> USB-UART мост, не HID"
                ;;
            usbhid)
                echo "    [i] Драйвер usbhid -> HID-интерфейс"
                ;;
            cdc_acm)
                echo "    [i] Драйвер cdc_acm -> CDC ACM (виртуальный COM-порт), не HID"
                ;;
        esac
    done
    echo
done

if [ "$found_any" -eq 0 ]; then
    echo "  (подходящих USB-устройств в sysfs не найдено)"
    echo
fi

# ---------------------------------------------------------------------------
# 3. Подсказка по типовым платам ATmega32U4
# ---------------------------------------------------------------------------
echo "--- 3. Типовые VID/PID плат ATmega32U4 (подсказка) ---"
print_known_boards
echo

# ---------------------------------------------------------------------------
# 4. lsusb -v -d VID:PID: фрагменты дескрипторов
# ---------------------------------------------------------------------------
echo "--- 4. lsusb -v: фрагменты дескрипторов ---"
if command -v lsusb >/dev/null 2>&1; then
    if [ -n "$FILTER" ]; then
        v_out="$(lsusb -v -d "$FILTER" 2>/dev/null || true)"
    else
        v_out="$(lsusb -v 2>/dev/null || true)"
    fi
    if [ -n "$v_out" ]; then
        printf '%s\n' "$v_out" | grep -E \
            'bcdUSB|bMaxPacketSize0|idVendor|idProduct|bInterfaceClass|bInterfaceSubClass|bInterfaceProtocol|HID Device Descriptor|Report Descriptor|wMaxPacketSize|bInterval|Endpoint Descriptor' \
            | sed 's/^/  /' | head -n 120 || true
        if [ -z "$(printf '%s\n' "$v_out" | grep -E 'bcdUSB|bInterfaceClass|HID Device Descriptor' || true)" ]; then
            echo "  (нужные поля не найдены)"
        fi
    else
        echo "  (нет данных lsusb -v: устройство не найдено или нет прав)"
    fi
else
    echo "  (lsusb не установлен)"
fi
echo

# ---------------------------------------------------------------------------
# 5. hidraw и tty (Caterina/CDC, USB-UART)
# ---------------------------------------------------------------------------
echo "--- 5. hidraw и последовательные устройства ---"
if [ -d /sys/class/hidraw ]; then
    for hr in /sys/class/hidraw/hidraw*; do
        [ -e "$hr" ] || continue
        hname="$(basename "$hr")"
        found_hidraw=1
        echo "  sysfs: $hr"
        if [ -e "/dev/$hname" ]; then
            ls -l "/dev/$hname" 2>/dev/null | sed 's/^/    /' || true
            if command -v udevadm >/dev/null 2>&1; then
                udevadm info --query=all --name="/dev/$hname" 2>/dev/null | sed 's/^/    /' || true
            fi
        else
            echo "    (/dev/$hname отсутствует)"
        fi
    done
    if [ "$found_hidraw" -eq 0 ]; then
        echo "  (hidraw-узлов нет: HID-интерфейс не найден или usbhid не привязан)"
    fi
else
    echo "  (нет /sys/class/hidraw: hidraw не поддерживается ядром или HID не найден)"
fi

for tty in /dev/ttyUSB* /dev/ttyACM*; do
    [ -e "$tty" ] || continue
    echo "  tty: $tty"
    ls -l "$tty" 2>/dev/null | sed 's/^/    /' || true
done
if ! ls /dev/ttyUSB* /dev/ttyACM* >/dev/null 2>&1; then
    echo "  (/dev/ttyUSB* и /dev/ttyACM* не найдены)"
fi
echo "  Подсказка: /dev/ttyACM* — Caterina (загрузчик) или CDC ACM; /dev/ttyUSB* — USB-UART мост."
echo

# ---------------------------------------------------------------------------
# 6. dmesg (если доступен)
# ---------------------------------------------------------------------------
echo "--- 6. dmesg (фрагмент) ---"
if command -v dmesg >/dev/null 2>&1; then
    dmesg_out="$(dmesg 2>/dev/null || true)"
    if [ -n "$dmesg_out" ]; then
        printf '%s\n' "$dmesg_out" | grep -iE \
            'usb|hid|usbhid|full-speed|low-speed|caterina|cdc_acm|ttyACM|hidraw' \
            | tail -n 30 | sed 's/^/  /' || true
    else
        echo "  (dmesg недоступен без root — это не ошибка)"
    fi
else
    echo "  (dmesg не установлен)"
fi
echo

# ---------------------------------------------------------------------------
# 7. udevadm info для найденных USB-устройств
# ---------------------------------------------------------------------------
echo "--- 7. udevadm info ---"
if command -v udevadm >/dev/null 2>&1; then
    shown=0
    for dev in /sys/bus/usb/devices/*; do
        [ -d "$dev" ] || continue
        [ -f "$dev/idVendor" ] && [ -f "$dev/idProduct" ] || continue
        dvid="$(to_lower "$(read_trimmed "$dev/idVendor")")"
        dpid="$(to_lower "$(read_trimmed "$dev/idProduct")")"
        if [ -n "$FILTER" ] && [ "$dvid:$dpid" != "$FILTER" ]; then
            continue
        fi
        echo "  path: $dev"
        udevadm info --query=all --path="$dev" 2>/dev/null | sed 's/^/    /' || true
        shown=1
    done
    if [ "$shown" -eq 0 ]; then
        echo "  (подходящих USB-устройств для udevadm не найдено)"
    fi
else
    echo "  (udevadm не установлен)"
fi
echo

# ---------------------------------------------------------------------------
# 8. Итог
# ---------------------------------------------------------------------------
echo "--- 8. Итог ---"
rc=1
if [ "$found_fullspeed_hid" -eq 1 ]; then
    echo "  Похоже на native USB FS HID (ATmega32U4 или другой native MCU):"
    echo "  speed=12, bInterfaceClass=03. Проверить lsusb -v (bcdUSB 0x0200,"
    echo "  HID 0x21, wMaxPacketSize <= 64, bInterval) и /dev/hidrawN."
    rc=0
elif [ "$found_hid" -eq 1 ] && [ "$found_lowspeed_hid" -eq 0 ]; then
    echo "  HID-интерфейс найден (bInterfaceClass=03), но скорость не определена."
    echo "  Проверить speed в sysfs (12 — full-speed, 1.5 — low-speed) и lsusb -v."
    rc=0
elif [ "$found_lowspeed_hid" -eq 1 ]; then
    echo "  Найден только low-speed HID (speed=1.5): это V-USB/ATmega328PB,"
    echo "  НЕ ATmega32U4. См. arduino-nano-v3.md."
    rc=1
elif [ "$found_uart_bridge" -eq 1 ]; then
    echo "  Найден USB-UART мост (виртуальный COM-порт, обычно vendor-specific), НЕ HID."
    echo "  Для native USB HID нужна плата на ATmega32U4 (Leonardo/Pro Micro/Teensy 2.0)."
    rc=1
elif [ "$found_any" -eq 1 ]; then
    echo "  USB-устройство найдено, но HID-интерфейс (bInterfaceClass=03) или"
    echo "  full-speed HID не обнаружен. Проверить lsusb -v, драйверы и speed."
    rc=1
else
    echo "  Устройство не найдено (sysfs/lsusb)."
    rc=1
fi
if [ "$found_hidraw" -eq 1 ]; then
    echo "  hidraw-узлы присутствуют в системе (см. раздел 5)."
else
    echo "  hidraw-узлов нет."
fi
echo

exit "$rc"
