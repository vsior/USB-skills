#!/bin/sh
# decode-report-descriptor.sh — разбор HID report descriptor (hex).
#
# Принимает hex-строку или файл с hex-байтами. Если установлены hid-decode
# (hid-tools) или hidrd-convert (hidrd) — вызывает их. Иначе выводит
# встроенную сводку: количество Main/Global/Local item'ов, баланс
# Collection/End Collection, суммарные размеры Input/Output/Feature
# по Report ID (Report Size * Report Count).
#
# Использование:
#   ./decode-report-descriptor.sh "05 01 09 06 A1 01 ... C0"
#   ./decode-report-descriptor.sh report-descriptor-keyboard.hex
#   cat report.hex | ./decode-report-descriptor.sh -
#
# Коды возврата:
#   0 — дескриптор разобран;
#   1 — ошибка входных данных (не hex, обрезанный item);
#   2 — неверное использование / файл не найден.
set -eu

PROG="$(basename "$0")"

usage() {
    cat >&2 <<EOF
Usage: $PROG <hex-string | file | ->
  hex-string  байты через пробел/без пробелов, можно с комментариями '#' и 0x
  file        файл с hex-байтами
  -           читать hex из stdin
EOF
}

die_usage() {
    echo "ERROR: $*" >&2
    usage
    exit 2
}

die_input() {
    echo "ERROR: $*" >&2
    exit 1
}

[ "$#" -eq 1 ] || die_usage "ожидается ровно один аргумент"

INPUT="$1"

if [ "$INPUT" = "-" ]; then
    RAW="$(cat)"
elif [ -f "$INPUT" ]; then
    RAW="$(cat "$INPUT")"
elif [ -e "$INPUT" ]; then
    die_usage "не является файлом: $INPUT"
else
    # Строка с hex (может содержать пробелы). Если это похоже на путь
    # с расширением .hex и файла нет — сообщаем об ошибке файла.
    case "$INPUT" in
        */*|*.hex|*.txt|*.bin)
            die_usage "файл не найден: $INPUT"
            ;;
    esac
    RAW="$INPUT"
fi

# ---------------------------------------------------------------------------
# Нормализация и валидация hex
# ---------------------------------------------------------------------------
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
    ERR\ *) die_input "${NORM#ERR }" ;;
    *) die_input "внутренняя ошибка нормализации" ;;
esac

BYTE_COUNT=$(( ${#HEX} / 2 ))
[ "$BYTE_COUNT" -gt 0 ] || die_input "нет байт"
[ "$BYTE_COUNT" -le 4096 ] || die_input "дескриптор слишком длинный: $BYTE_COUNT байт"

# Подготовка временных файлов (только при наличии внешних инструментов).
TMP_DIR="${TMPDIR:-/tmp}"
TMP_BIN="$TMP_DIR/usb-hid-desc.$$.bin"
TMP_HEX="$TMP_DIR/usb-hid-desc.$$.hex"
cleanup() {
    rm -f "$TMP_BIN" "$TMP_HEX" 2>/dev/null || true
}
trap cleanup EXIT INT TERM

hexval_awk='
function hexval(c,   p) {
    p = index("0123456789abcdef", tolower(c))
    return p - 1
}'

# Бинарный и текстовый (через пробел) файлы для внешних утилит.
printf '%s\n' "$HEX" | awk "$hexval_awk"'
{
    hex = $0
    n = length(hex)
    for (i = 1; i <= n; i += 2) {
        b = hexval(substr(hex, i, 1)) * 16 + hexval(substr(hex, i + 1, 1))
        printf "%c", b
    }
}' > "$TMP_BIN"

printf '%s\n' "$HEX" | awk '
{
    hex = $0
    n = length(hex)
    out = ""
    for (i = 1; i <= n; i += 2) {
        if (i > 1) out = out " "
        out = out substr(hex, i, 2)
    }
    print out
}' > "$TMP_HEX"

# ---------------------------------------------------------------------------
# Внешние инструменты: hid-decode / hidrd-convert
# ---------------------------------------------------------------------------
if command -v hid-decode >/dev/null 2>&1; then
    if OUT="$(hid-decode "$TMP_BIN" 2>/dev/null)" && [ -n "$OUT" ]; then
        echo "=== hid-decode ==="
        printf '%s\n' "$OUT"
        exit 0
    fi
    echo "WARN: hid-decode не смог разобрать дескриптор, используется встроенный разбор" >&2
fi

if command -v hidrd-convert >/dev/null 2>&1; then
    if OUT="$(hidrd-convert -i hex -o spec "$TMP_HEX" 2>/dev/null)" && [ -n "$OUT" ]; then
        echo "=== hidrd-convert ==="
        printf '%s\n' "$OUT"
        exit 0
    fi
    echo "WARN: hidrd-convert не смог разобрать дескриптор, используется встроенный разбор" >&2
fi

# ---------------------------------------------------------------------------
# Встроенный разбор на awk (POSIX)
# ---------------------------------------------------------------------------
printf '%s\n' "$HEX" | awk '
function hexval(c,   p) {
    p = index("0123456789abcdef", tolower(c))
    return p - 1
}
function bytes_to_hex(bytes, from, to,   i, s) {
    s = ""
    for (i = from; i <= to; i++) {
        s = s sprintf("%02x", bytes[i])
        if (i < to) s = s " "
    }
    return s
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
    total_main = 0
    total_global = 0
    total_local = 0
    total_long = 0
    collections = 0
    end_collections = 0
    depth = 0
    min_depth = 0
    report_id = 0
    report_size = 0
    report_count = 0
    errors = 0
    warn_balance = 0

    i = 1
    while (i <= nbytes) {
        prefix = b[i]

        if (prefix == 254) { # Long item 0xFE
            if (i + 2 > nbytes) {
                printf("ERROR: обрезанный long item на байте %d\n", i - 1)
                errors++
                break
            }
            dsize = b[i + 1]
            if (i + 2 + dsize > nbytes) {
                printf("ERROR: long item выходит за пределы дескриптора (байт %d)\n", i - 1)
                errors++
                break
            }
            total_long++
            i += 3 + dsize
            continue
        }

        size_code = prefix % 4
        dsize = (size_code == 3) ? 4 : size_code
        itype = int(prefix / 4) % 4
        tag = int(prefix / 16)

        if (i + dsize > nbytes) {
            printf("ERROR: обрезанный item на байте %d (нужно %d байт данных)\n",
                   i - 1, dsize)
            errors++
            break
        }

        val = 0
        for (k = 0; k < dsize; k++) {
            val += b[i + 1 + k] * (2 ^ (8 * k))
        }

        if (itype == 0) { # Main
            total_main++
            if (tag == 10) { # Collection
                depth++
                collections++
                if (depth > 0) max_depth = depth
            } else if (tag == 12) { # End Collection
                depth--
                end_collections++
                if (depth < 0) min_depth = depth
            } else if (tag == 8 || tag == 9 || tag == 11) {
                kind = (tag == 8) ? "Input" : ((tag == 9) ? "Output" : "Feature")
                key = kind SUBSEP report_id
                bits = report_size * report_count
                bits_by[key] += bits
                fields_by[key]++
                if (val % 2 == 1) {
                    const_bits_by[key] += bits
                }
                ids[report_id] = 1
            }
        } else if (itype == 1) { # Global
            total_global++
            if (tag == 7) report_size = val
            else if (tag == 8) report_id = val
            else if (tag == 9) report_count = val
        } else if (itype == 2) { # Local
            total_local++
        } else {
            printf("WARN: зарезервированный тип item (bType=3) на байте %d\n", i - 1)
        }

        i += 1 + dsize
    }

    print "=== HID Report Descriptor: сводка ==="
    printf("Байт: %d (0x%x)\n", nbytes, nbytes)
    printf("Items: Main=%d, Global=%d, Local=%d", total_main, total_global, total_local)
    if (total_long > 0) printf(", Long=%d", total_long)
    printf("\n")
    printf("Collections: открыто=%d, закрыто=%d, итоговая глубина=%d\n",
           collections, end_collections, depth)

    if (collections == 0) {
        print "WARN: нет ни одной Collection (ожидается Collection (Application))"
        warn_balance = 1
    }
    if (depth > 0) {
        printf("WARN: отсутствует %d End Collection (дескриптор не закрыт)\n", depth)
        warn_balance = 1
    }
    if (depth < 0) {
        printf("WARN: лишние End Collection: глубина уходила в %d\n", min_depth)
        warn_balance = 1
    }

    print "Отчёты (Report Size * Report Count, байты = ceil(биты/8)):"
    any_report = 0
    for (id = 0; id <= 255; id++) {
        if (!(id in ids)) continue
        any_report = 1
        if (id == 0) {
            printf("  Report ID 0 (без ID):\n")
        } else {
            printf("  Report ID %d (на шине +1 байт ID):\n", id)
        }
        for (ti = 1; ti <= 3; ti++) {
            kind = (ti == 1) ? "Input" : ((ti == 2) ? "Output" : "Feature")
            key = kind SUBSEP id
            if (!(key in bits_by)) continue
            bits = bits_by[key]
            bytes = int((bits + 7) / 8)
            wire = bytes + ((id == 0) ? 0 : 1)
            printf("    %-7s %4d бит = %3d байт (полей: %d", kind, bits, bytes, fields_by[key])
            if (const_bits_by[key] > 0) {
                printf(", constant: %d бит", const_bits_by[key])
            }
            printf(")")
            if (id != 0) printf(", на шине: %d байт", wire)
            printf("\n")
        }
    }
    if (!any_report) {
        print "  (нет Main items Input/Output/Feature)"
    }

    if (warn_balance != 0 && errors == 0) {
        print "ВНИМАНИЕ: структура Collection/End Collection требует проверки"
    }
    if (errors > 0) {
        printf("Ошибок разбора: %d\n", errors)
        exit 1
    }
    exit 0
}'
