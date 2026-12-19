#!/bin/sh
# check-hid-descriptor.sh — проверить configuration descriptor HID-устройства.
#
# Принимает hex-строку или файл с hex-байтами configuration descriptor
# (обычно вывод GET_DESCRIPTOR Configuration из lsusb -v или usbmon).
# Проверяет:
#   - bLength, bDescriptorType, wTotalLength (совпадает с длиной буфера);
#   - interface descriptor с bInterfaceClass=0x03;
#   - HID descriptor 0x21 внутри интерфейса (bLength, bcdHID, bNumDescriptors,
#     Report descriptor 0x22, wDescriptorLength > 0);
#   - endpoint descriptor: interrupt (bmAttributes & 0x03 == 0x03), IN,
#     wMaxPacketSize (1..64 для FS), bInterval (1..255);
#   - bNumEndpoints соответствует числу найденных endpoint-ов интерфейса.
#
# Использование:
#   ./check-hid-descriptor.sh "09 02 22 00 01 01 00 80 32 ..."
#   ./check-hid-descriptor.sh config.hex
#   cat config.hex | ./check-hid-descriptor.sh -
#
# Коды возврата:
#   0 — проверки пройдены;
#   1 — найдены ошибки структуры/дескрипторов;
#   2 — неверное использование или нечитаемый вход.
set -eu

PROG="$(basename "$0")"

usage() {
    cat >&2 <<EOF
Usage: $PROG <hex-string | file | ->
  hex-string  байты configuration descriptor в hex (пробелы/0x/комментарии допустимы)
  file        файл с hex-байтами
  -           читать hex из stdin
EOF
}

die_usage() {
    echo "ERROR: $*" >&2
    usage
    exit 2
}

[ "$#" -eq 1 ] || die_usage "ожидается ровно один аргумент"

INPUT="$1"

if [ "$INPUT" = "-" ]; then
    RAW="$(cat)"
elif [ -f "$INPUT" ]; then
    RAW="$(cat "$INPUT")"
else
    case "$INPUT" in
        */*|*.hex|*.txt|*.bin)
            die_usage "файл не найден: $INPUT"
            ;;
    esac
    RAW="$INPUT"
fi

NORM="$(printf '%s\n' "$RAW" | awk '
{
    line = $0
    sub(/#.*/, "", line)
    gsub(/0[xX]/, "", line)
    gsub(/[[:space:],:;]/, "", line)
    all = all line
}
END {
    if (length(all) == 0) {
        print "ERR пустой ввод: нет hex-байт"
        exit 0
    }
    if (all !~ /^[0-9A-Fa-f]+$/) {
        print "ERR недопустимые символы: ожидается только hex"
        exit 0
    }
    if (length(all) % 2 != 0) {
        print "ERR нечётное число hex-цифр: " length(all)
        exit 0
    }
    print "OK " tolower(all)
}')"

case "$NORM" in
    OK\ *) HEX="${NORM#OK }" ;;
    ERR\ *) echo "ERROR: ${NORM#ERR }" >&2; exit 2 ;;
    *) echo "ERROR: внутренняя ошибка нормализации" >&2; exit 2 ;;
esac

printf '%s\n' "$HEX" | awk '
function hexval(c,   p) {
    p = index("0123456789abcdef", tolower(c))
    return p - 1
}
{
    hex = $0
    n = length(hex)
    nbytes = n / 2
    for (i = 1; i <= nbytes; i++) {
        b[i] = hexval(substr(hex, i * 2 - 1, 1)) * 16 + hexval(substr(hex, i * 2, 1))
    }
}
END {
    errors = 0
    warnings = 0

    if (nbytes < 9) {
        print "ERROR: слишком короткий буфер: " nbytes " байт"
        exit 1
    }

    print "=== HID configuration descriptor check ==="
    printf("Буфер: %d байт (0x%x)\n", nbytes, nbytes)

    if (b[1] != 9 || b[2] != 2) {
        printf("ERROR: ожидается configuration descriptor (09 02 ...), получено %02x %02x\n", b[1], b[2])
        errors++
    }

    wtotal = b[3] + b[4] * 256
    num_ifaces = b[5]
    printf("wTotalLength=%d (0x%04x), bNumInterfaces=%d\n", wtotal, wtotal, num_ifaces)

    if (wtotal != nbytes) {
        printf("ERROR: wTotalLength=%d не совпадает с длиной буфера %d\n", wtotal, nbytes)
        errors++
    }
    if (num_ifaces < 1) {
        printf("ERROR: bNumInterfaces=%d (должно быть >= 1)\n", num_ifaces)
        errors++
    }

    # Проход по дескрипторам
    i = 1
    found_hid_iface = 0
    found_hid_desc = 0
    found_report_desc = 0
    found_ep_in = 0
    hid_iface_num = -1
    hid_iface_endpoints = 0
    declared_endpoints = -1
    hid_desc_report_len = 0
    hid_desc_type_report = 0
    hid_desc_bnum = 0
    cur_iface = -1
    in_hid_iface = 0
    hid_iface_ep_in = 0
    hid_iface_ep_count = 0

    while (i <= nbytes) {
        blen = b[i]
        dtype = b[i + 1]

        if (blen == 0) {
            printf("ERROR: bLength=0 на смещении %d (0x%02x)\n", i - 1, i - 1)
            errors++
            break
        }
        if (i + blen - 1 > nbytes) {
            printf("ERROR: дескриптор на смещении %d выходит за пределы буфера\n", i - 1)
            errors++
            break
        }

        if (dtype == 4) { # Interface
            if (blen < 9) {
                printf("ERROR: interface descriptor слишком короткий (bLength=%d)\n", blen)
                errors++
            } else {
                cur_iface = b[i + 2]
                alt = b[i + 3]
                declared_endpoints = b[i + 4]
                cls = b[i + 5]
                subcls = b[i + 6]
                proto = b[i + 7]
                printf("Interface %d (alt=%d): class=0x%02x subclass=%d protocol=%d bNumEndpoints=%d\n",
                       cur_iface, alt, cls, subcls, proto, declared_endpoints)
                if (cls == 3) {
                    found_hid_iface = 1
                    hid_iface_num = cur_iface
                    in_hid_iface = 1
                    hid_iface_ep_count = 0
                    hid_iface_ep_in = 0
                    hid_iface_declared_ep = declared_endpoints
                } else {
                    in_hid_iface = 0
                }
            }
        } else if (dtype == 33) { # HID descriptor
            if (blen < 9) {
                printf("ERROR: HID descriptor слишком короткий (bLength=%d)\n", blen)
                errors++
            } else {
                found_hid_desc = 1
                bcdhid = b[i + 2] + b[i + 3] * 256
                bcountry = b[i + 4]
                bnum = b[i + 5]
                printf("HID descriptor: bcdHID=0x%04x bCountryCode=%d bNumDescriptors=%d\n",
                       bcdhid, bcountry, bnum)
                hid_desc_bnum = bnum
                if (bnum < 1) {
                    printf("ERROR: bNumDescriptors=%d (должно быть >= 1)\n", bnum)
                    errors++
                }
                pos = i + 6
                for (k = 0; k < bnum; k++) {
                    if (pos + 2 > i + blen - 1) {
                        printf("ERROR: HID descriptor короче, чем bNumDescriptors*3 + 6\n")
                        errors++
                        break
                    }
                    rtype = b[pos]
                    rlen = b[pos + 1] + b[pos + 2] * 256
                    printf("  class descriptor[%d]: type=0x%02x wDescriptorLength=%d\n",
                           k, rtype, rlen)
                    if (rtype == 34) {
                        found_report_desc = 1
                        hid_desc_report_len = rlen
                        hid_desc_type_report = 1
                        if (rlen == 0) {
                            printf("ERROR: wDescriptorLength=0 для report descriptor\n")
                            errors++
                        }
                    }
                    pos += 3
                }
                if (!in_hid_iface) {
                    printf("WARN: HID descriptor вне HID-интерфейса (bInterfaceClass != 0x03)\n")
                    warnings++
                }
            }
        } else if (dtype == 5) { # Endpoint
            if (blen < 7) {
                printf("ERROR: endpoint descriptor слишком короткий (bLength=%d)\n", blen)
                errors++
            } else {
                addr = b[i + 2]
                attr = b[i + 3]
                mps = b[i + 4] + b[i + 5] * 256
                interval = b[i + 6]
                printf("Endpoint 0x%02x: attr=0x%02x mps=%d interval=%d\n",
                       addr, attr, mps, interval)
                if (in_hid_iface) {
                    hid_iface_ep_count++
                    if ((attr % 4) == 3) {
                        if (int(addr / 128) % 2 == 1) {
                            hid_iface_ep_in = 1
                            if (mps < 1 || mps > 64) {
                                printf("ERROR: wMaxPacketSize=%d вне 1..64 для FS interrupt IN\n", mps)
                                errors++
                            }
                            if (interval < 1 || interval > 255) {
                                printf("ERROR: bInterval=%d вне 1..255\n", interval)
                                errors++
                            }
                        }
                    }
                }
            }
        }

        i += blen
    }

    if (!found_hid_iface) {
        printf("ERROR: не найден interface с bInterfaceClass=0x03\n")
        errors++
    }
    if (!found_hid_desc) {
        printf("ERROR: не найден HID descriptor 0x21\n")
        errors++
    }
    if (!found_report_desc) {
        printf("ERROR: в HID descriptor не найден Report descriptor 0x22\n")
        errors++
    }
    if (found_hid_iface) {
        if (hid_iface_declared_ep != hid_iface_ep_count) {
            printf("ERROR: bNumEndpoints=%d, фактически endpoint-ов %d\n",
                   hid_iface_declared_ep, hid_iface_ep_count)
            errors++
        }
        if (!hid_iface_ep_in) {
            printf("ERROR: не найден interrupt IN endpoint (bmAttributes&0x03==0x03, бит 7=1)\n")
            errors++
        }
        printf("HID interface %d: endpoints=%d, interrupt IN=%s\n",
               hid_iface_num, hid_iface_ep_count,
               hid_iface_ep_in ? "да" : "нет")
    }
    if (found_report_desc) {
        printf("Report descriptor: wDescriptorLength=%d байт\n", hid_desc_report_len)
    }

    printf("Ошибок: %d, предупреждений: %d\n", errors, warnings)
    if (errors > 0) {
        exit 1
    }
    print "OK: configuration descriptor HID корректен"
    exit 0
}'
