#!/bin/sh
# check-arduino-nano-hid.sh — диагностика Arduino Nano v3.0 (ATmega328PB)
# на Linux: USB-UART мост это или HID (в т.ч. V-USB low-speed).
#
# ВАЖНО: ATmega328PB не имеет аппаратного USB. Если в системе виден
# CH340/FT232/CP210x — это USB-UART мост (виртуальный COM-порт, в обиходе
# CDC ACM; фактический класс зависит от моста), а не HID. Настоящий HID
# на ATmega328PB возможен только через V-USB (low-speed) с аппаратной
# доработкой (D+ PD2/INT0, D− PD4, pull-up, стабилитроны, кварц 16 МГц,
# отключение моста от линий USB).
#
# Только чтение: скрипт не загружает модули, не запускает udevadm trigger,
# не пишет в sysfs и не меняет настройки системы.
#
# Использование:
#   ./check-arduino-nano-hid.sh              # сканировать все USB-устройства
#   ./check-arduino-nano-hid.sh 16c0:05dc    # только указанный VID:PID
#
# Коды возврата:
#   0 — найден HID-интерфейс (bInterfaceClass=03);
#   1 — HID не найден (только USB-UART мост или устройство не найдено);
#   2 — неверное использование/аргументы.
set -eu

PROG="$(basename "$0")"

usage() {
    cat >&2 <<EOF
Usage: $PROG [VID:PID]
  без аргумента  сканировать все USB-устройства (sysfs, lsusb, hidraw, dmesg)
  VID:PID        фильтр по идентификатору USB-устройства, например 16c0:05dc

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

# Печать известных USB-UART мостов (подсказка, не утверждение).
print_known_bridges() {
    cat <<'EOF'
  Типовые VID/PID USB-UART мостов (проверять lsusb -v; клоны/ревизии бывают разными):
    1a86:7523  CH340/CH341   -> драйвер ch341,    /dev/ttyUSB*  (vendor-specific, НЕ HID;
                                у CH341 PID может отличаться — сверять lsusb -v)
    0403:6001  FT232R        -> драйвер ftdi_sio, /dev/ttyUSB*  (vendor-specific, НЕ HID)
    10c4:ea60  CP2102/CP2102N -> драйвер cp210x,  /dev/ttyUSB*  (vendor-specific, НЕ HID)
    067b:2303  PL2303        -> драйвер pl2303,   /dev/ttyUSB*  (vendor-specific, НЕ HID)
  CDC ACM (другой мост/MCU) -> /dev/ttyACM*; виртуальный COM-порт, но не HID.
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

echo "=== Arduino Nano v3.0 / ATmega328PB: USB-UART vs HID ==="
echo "Напоминание: ATmega328PB не имеет аппаратного USB."
echo "  - CH340/FT232/CP210x/PL2303 = USB-UART мост (виртуальный COM-порт, не HID);"
echo "  - настоящий HID на ATmega328PB возможен только через V-USB (low-speed)"
echo "    и требует аппаратной доработки (D+ PD2/INT0, D− PD4, pull-up, стабилитроны, кварц 16 МГц)."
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
        1a86:7523|0403:6001|10c4:ea60|067b:2303)
            found_uart_bridge=1
            echo "  [!] Похоже на USB-UART мост (типовой VID/PID), это не HID"
            ;;
    esac

    if [ "$dspeed" = "1.5" ]; then
        echo "  [i] speed=1.5 -> low-speed (возможный V-USB)"
    elif [ "$dspeed" = "12" ]; then
        echo "  [i] speed=12 -> full-speed"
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
                echo "    [i] low-speed HID -> возможный V-USB"
            elif [ "$dspeed" = "12" ]; then
                found_fullspeed_hid=1
                echo "    [i] full-speed HID -> это не V-USB low-speed"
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
        esac
    done
    echo
done

if [ "$found_any" -eq 0 ]; then
    echo "  (подходящих USB-устройств в sysfs не найдено)"
    echo
fi

# ---------------------------------------------------------------------------
# 3. Подсказка по известным USB-UART мостам
# ---------------------------------------------------------------------------
echo "--- 3. Типовые USB-UART мосты (подсказка) ---"
print_known_bridges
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
            'bcdUSB|bMaxPacketSize0|bInterfaceClass|bInterfaceSubClass|bInterfaceProtocol|HID Device Descriptor|Report Descriptor|wMaxPacketSize|bInterval|idVendor|idProduct' \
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
# 5. hidraw и tty (USB-UART)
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
echo

# ---------------------------------------------------------------------------
# 6. dmesg (если доступен)
# ---------------------------------------------------------------------------
echo "--- 6. dmesg (фрагмент) ---"
if command -v dmesg >/dev/null 2>&1; then
    dmesg_out="$(dmesg 2>/dev/null || true)"
    if [ -n "$dmesg_out" ]; then
        printf '%s\n' "$dmesg_out" | grep -iE \
            'usb|hid|usbhid|ch341|ftdi_sio|cp210x|pl2303|ttyUSB|ttyACM|low-speed' \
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
if [ "$found_lowspeed_hid" -eq 1 ]; then
    echo "  Возможный V-USB HID (low-speed, bInterfaceClass=03):"
    echo "  проверить дескрипторы (lsusb -v: bcdUSB 1.10, bMaxPacketSize0 8,"
    echo "  HID 0x21, wMaxPacketSize <= 8, bInterval low-speed) и /dev/hidrawN."
elif [ "$found_fullspeed_hid" -eq 1 ]; then
    echo "  HID full-speed (speed=12): это не V-USB low-speed"
    echo "  (аппаратный USB-контроллер или другой мост/плата)."
elif [ "$found_hid" -eq 1 ]; then
    echo "  HID-интерфейс найден (bInterfaceClass=03); скорость не определена —"
    echo "  проверить speed в sysfs и дескрипторы через lsusb -v."
elif [ "$found_uart_bridge" -eq 1 ]; then
    echo "  Найден USB-UART мост (виртуальный COM-порт; обычно vendor-specific), НЕ HID."
    echo "  Для HID нужна аппаратная доработка V-USB (low-speed) или плата"
    echo "  с аппаратным USB (ATmega32U4, RP2040, STM32 и т.п.)."
elif [ "$found_any" -eq 1 ]; then
    echo "  USB-устройство найдено, но HID-интерфейс (bInterfaceClass=03) не обнаружен."
    echo "  Проверить lsusb -v, драйверы и speed в sysfs."
else
    echo "  Устройство не найдено (sysfs/lsusb)."
fi
if [ "$found_hidraw" -eq 1 ]; then
    echo "  hidraw-узлы присутствуют в системе (см. раздел 5)."
else
    echo "  hidraw-узлов нет."
fi
echo

if [ "$found_hid" -eq 1 ]; then
    exit 0
fi
exit 1
