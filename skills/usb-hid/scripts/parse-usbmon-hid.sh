#!/bin/sh
# parse-usbmon-hid.sh — выделить HID-запросы из текстового дампа usbmon.
#
# Поддерживает текст usbmon (формат /sys/kernel/debug/usb/usbmon/0u или Nu):
# строки URB и setup-пакеты вида "s 21 0a 00 00 00 00 00 00" или
# "s21 0a 0000 0000 0000". Выделяет control transfer с bmRequestType 0x21/0xA1
# (HID class requests GET/SET_REPORT, GET/SET_IDLE, GET/SET_PROTOCOL) и
# GET_DESCRIPTOR HID 0x2100 / Report 0x2200.
#
# Использование:
#   ./parse-usbmon-hid.sh usbmon.txt
#   sudo cat /sys/kernel/debug/usb/usbmon/0u | ./parse-usbmon-hid.sh -
#   ./parse-usbmon-hid.sh 1234:5678 usbmon.txt   # фильтр по VID:PID
#   ./parse-usbmon-hid.sh usbmon.txt 1234:5678   # порядок аргументов любой
#
# Фильтр VID:PID использует device descriptor (12 01 ...), встретившийся в
# дампе для bus:dev; без такого дескриптора устройство не будет сопоставлено.
#
# Коды возврата:
#   0 — разбор выполнен;
#   1 — ошибка чтения входного файла;
#   2 — неверное использование.
set -eu

PROG="$(basename "$0")"

usage() {
    cat >&2 <<EOF
Usage: $PROG [VID:PID] <file | -> [VID:PID]
  file | -    файл дампа usbmon или stdin
  VID:PID     необязательный фильтр, например 1234:5678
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

[ "$#" -ge 1 ] && [ "$#" -le 2 ] || die_usage "ожидается 1 или 2 аргумента"

INPUT=""
FILTER=""

for arg in "$@"; do
    if printf '%s\n' "$arg" | grep -Eq '^[0-9A-Fa-f]{4}:[0-9A-Fa-f]{4}$'; then
        [ -z "$FILTER" ] || die_usage "VID:PID указан дважды"
        FILTER="$(printf '%s' "$arg" | tr 'A-F' 'a-f')"
    else
        [ -z "$INPUT" ] || die_usage "лишний аргумент: $arg"
        INPUT="$arg"
    fi
done

[ -n "$INPUT" ] || die_usage "не указан файл или '-' для stdin"

if [ "$INPUT" = "-" ]; then
    RAW="$(cat)"
else
    [ -f "$INPUT" ] || die_error "файл не найден: $INPUT"
    [ -r "$INPUT" ] || die_error "файл не читается: $INPUT"
    RAW="$(cat "$INPUT")"
fi

printf '%s\n' "$RAW" | awk -v filter="$FILTER" '
function hexval(c,   p) {
    p = index("0123456789abcdef", tolower(c))
    return p - 1
}
function is_hex(s) {
    return s ~ /^[0-9A-Fa-f]+$/
}
function hexbytes_to_string(toks, start, end,   i, out) {
    out = ""
    for (i = start; i <= end; i++) {
        out = out (out == "" ? "" : " ") toks[i]
    }
    return out
}
function report_type_name(t) {
    if (t == 1) return "Input"
    if (t == 2) return "Output"
    if (t == 3) return "Feature"
    return "unknown(" t ")"
}
function descriptor_type_name(t) {
    if (t == 33) return "HID"
    if (t == 34) return "Report"
    if (t == 1) return "Device"
    if (t == 2) return "Configuration"
    if (t == 3) return "String"
    return sprintf("0x%02x", t)
}
function decode_setup(hex16,   b1, b2, b3, b4, b5, b6, b7, b8,
                      bm, req, wv, wi, wl, kind, desc, extra) {
    b1 = hexval(substr(hex16, 1, 1)) * 16 + hexval(substr(hex16, 2, 1))
    b2 = hexval(substr(hex16, 3, 1)) * 16 + hexval(substr(hex16, 4, 1))
    b3 = hexval(substr(hex16, 5, 1)) * 16 + hexval(substr(hex16, 6, 1))
    b4 = hexval(substr(hex16, 7, 1)) * 16 + hexval(substr(hex16, 8, 1))
    b5 = hexval(substr(hex16, 9, 1)) * 16 + hexval(substr(hex16, 10, 1))
    b6 = hexval(substr(hex16, 11, 1)) * 16 + hexval(substr(hex16, 12, 1))
    b7 = hexval(substr(hex16, 13, 1)) * 16 + hexval(substr(hex16, 14, 1))
    b8 = hexval(substr(hex16, 15, 1)) * 16 + hexval(substr(hex16, 16, 1))

    bm = b1
    req = b2
    wv = b3 + b4 * 256
    wi = b5 + b6 * 256
    wl = b7 + b8 * 256

    kind = ""
    extra = ""

    if (int(bm / 32) % 4 == 1 && (bm % 32) == 1) {
        # HID class request к интерфейсу
        if (req == 1) {
            kind = "HID GET_REPORT"
            extra = "report_type=" report_type_name(int(wv / 256)) \
                    " report_id=" (wv % 256) " iface=" wi " wLength=" wl
        } else if (req == 2) {
            kind = "HID GET_IDLE"
            extra = "report_id=" (wv % 256) " iface=" wi " wLength=" wl
        } else if (req == 3) {
            kind = "HID GET_PROTOCOL"
            extra = "iface=" wi " wLength=" wl
        } else if (req == 9) {
            kind = "HID SET_REPORT"
            extra = "report_type=" report_type_name(int(wv / 256)) \
                    " report_id=" (wv % 256) " iface=" wi " wLength=" wl
        } else if (req == 10) {
            kind = "HID SET_IDLE"
            extra = "duration=" int(wv / 256) " (" int(wv / 256) * 4 \
                    " ms) report_id=" (wv % 256) " iface=" wi " wLength=" wl
        } else if (req == 11) {
            kind = "HID SET_PROTOCOL"
            extra = "protocol=" (wv == 0 ? "boot(0)" : (wv == 1 ? "report(1)" : wv)) \
                    " iface=" wi " wLength=" wl
        } else {
            return ""
        }
        return sprintf("bm=0x%02x bRequest=0x%02x wValue=0x%04x wIndex=%u wLength=%u | %s %s",
                       bm, req, wv, wi, wl, kind, extra)
    }

    if (bm == 129 && req == 6) {
        desc = int(wv / 256)
        if (desc == 34 || desc == 33) {
            kind = (desc == 34) ? "GET_DESCRIPTOR Report" : "GET_DESCRIPTOR HID"
            extra = "descriptor=" descriptor_type_name(desc) \
                    " index=" (wv % 256) " iface=" wi " wLength=" wl
            return sprintf("bm=0x%02x bRequest=0x%02x wValue=0x%04x wIndex=%u wLength=%u | %s %s",
                           bm, req, wv, wi, wl, kind, extra)
        }
    }

    return ""
}
{
    line = $0
    sub(/\r$/, "", line)
    if (line == "") next

    nf = split(line, tok, /[ \t]+/)
    if (nf >= 5 && (tok[1] == "")) {
        # mawk split с ведущими пробелами может дать пустой tok[1]
        for (i = 1; i < nf; i++) tok[i] = tok[i + 1]
        nf--
    }

    # Строка URB: "<id> <timestamp> <S|C> <тип>:<bus>:<dev>:<ep> <status> <len> <dir>"
    is_urb = 0
    urb_event = ""
    urb_type = ""
    urb_key = ""
    urb_status = ""
    urb_len = ""
    urb_dir = ""
    data_start = 0
    for (i = 1; i <= nf; i++) {
        if ((tok[i] == "S" || tok[i] == "C") && i + 1 <= nf && tok[i + 1] ~ /^[CIBZ][io]:[0-9]+:[0-9]+:[0-9]+$/) {
            is_urb = 1
            urb_event = tok[i]
            urb_type = tok[i + 1]
            urb_status = (i + 2 <= nf) ? tok[i + 2] : ""
            urb_len = (i + 3 <= nf) ? tok[i + 3] : ""
            urb_dir = (i + 4 <= nf) ? tok[i + 4] : ""
            # Ключ устройства: bus:dev:ep (без типа и суффикса направления)
            urb_key = substr(urb_type, index(urb_type, ":") + 1)
            for (j = i + 1; j <= nf; j++) {
                if (tok[j] == ">" || tok[j] == "<") {
                    data_start = j + 1
                    break
                }
            }
            break
        }
    }

    if (is_urb) {
        cur_key = urb_key
        cur_utype = urb_type
        cur_event = urb_event
        cur_status = urb_status
        cur_len = urb_len
        cur_dir = urb_dir
        cur_orig = line
        # Ключ без суффикса направления: bus:dev:ep
        cur_dev_key = urb_key

        # Ищем device descriptor в данных после > или <
        if (data_start > 0) {
            nbytes = 0
            for (i = data_start; i <= nf; i++) {
                t = tok[i]
                if (!is_hex(t) || (length(t) % 2) != 0) continue
                for (j = 1; j <= length(t); j += 2) {
                    nbytes++
                    dbyte[nbytes] = hexval(substr(t, j, 1)) * 16 + hexval(substr(t, j + 1, 1))
                }
            }
            if (nbytes >= 12 && dbyte[1] == 18 && dbyte[2] == 1) {
                vid = sprintf("%02x%02x", dbyte[10], dbyte[9])
                pid = sprintf("%02x%02x", dbyte[12], dbyte[11])
                dev_vidpid[cur_dev_key] = vid ":" pid
            }
        }
    }

    # Поиск setup-пакета: токен s или s<hex>
    setup_hex = ""
    setup_tok_index = 0
    for (i = 1; i <= nf; i++) {
        t = tok[i]
        if (t == "s") {
            setup_hex = ""
            setup_tok_index = i
            for (j = i + 1; j <= nf && length(setup_hex) < 16; j++) {
                tt = tok[j]
                if (!is_hex(tt)) break
                setup_hex = setup_hex tt
            }
            break
        }
        if (t ~ /^s[0-9A-Fa-f]+$/) {
            setup_hex = substr(t, 2)
            setup_tok_index = i
            for (j = i + 1; j <= nf && length(setup_hex) < 16; j++) {
                tt = tok[j]
                if (!is_hex(tt)) break
                setup_hex = setup_hex tt
            }
            break
        }
    }

    if (length(setup_hex) >= 16) {
        setup_hex = substr(setup_hex, 1, 16)
        decoded = decode_setup(setup_hex)

        if (decoded != "") {
            ctx_key = ""
            ctx_utype = ""
            ctx_event = ""
            ctx_status = ""
            ctx_len = ""
            ctx_orig = ""

            if (is_urb) {
                ctx_key = cur_key
                ctx_utype = cur_utype
                ctx_event = cur_event
                ctx_status = cur_status
                ctx_len = cur_len
                ctx_orig = cur_orig
            } else if (have_pending) {
                ctx_key = pend_key
                ctx_utype = pend_utype
                ctx_event = pend_event
                ctx_status = pend_status
                ctx_len = pend_len
                ctx_orig = pend_orig
            }

            show = 1
            if (filter != "") {
                if (ctx_key == "" || dev_vidpid[ctx_key] != filter) {
                    show = 0
                }
            }

            if (show) {
                printf("URB %s %s %s status=%s len=%s | setup=%s\n",
                       ctx_event, ctx_utype, ctx_key, ctx_status, ctx_len,
                       setup_hex)
                printf("  %s\n", decoded)
                if (ctx_orig != "") {
                    printf("  raw: %s\n", ctx_orig)
                }
                matched++
            }
        }
    }

    if (is_urb) {
        have_pending = 1
        pend_key = cur_key
        pend_utype = cur_utype
        pend_event = cur_event
        pend_status = cur_status
        pend_len = cur_len
        pend_orig = cur_orig
    }
}
END {
    if (filter != "" && matched == 0) {
        printf("WARN: не найдено HID-запросов для %s (нужен device descriptor в дампе)\n", filter) > "/dev/stderr"
    }
    printf("Найдено HID-запросов: %d\n", matched + 0)
}
'
