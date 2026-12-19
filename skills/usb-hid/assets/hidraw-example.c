/*
 * hidraw-example.c — минимальная host-утилита Linux для USB HID через hidraw.
 *
 * Что делает:
 *   1) открывает /dev/hidrawN (O_RDWR | O_NONBLOCK);
 *   2) читает HIDIOCGRAWINFO (VID/PID), HIDIOCGRDESCSIZE и HIDIOCGRDESC;
 *   3) делает одну попытку read() input-отчёта и разбирает битовые поля;
 *   4) с флагом --feature выполняет GET/SET feature-отчёта (Report ID 3)
 *      через HIDIOCGFEATURE / HIDIOCSFEATURE.
 *
 * Сборка:
 *   clang -std=c11 -Wall -Wextra -Wpedantic hidraw-example.c -o hidraw-example
 *
 * Запуск:
 *   ./hidraw-example /dev/hidraw0
 *   ./hidraw-example /dev/hidraw0 --feature
 *
 * Не требует libhidapi/libusb: только заголовки ядра Linux.
 * Требуются права на /dev/hidrawN (udev-правило, см. udev-rule-example.rules).
 *
 * Коды возврата: 0 — успех; 1 — ошибка выполнения; 2 — неверное использование.
 */
#include <errno.h>
#include <fcntl.h>
#include <linux/hidraw.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/ioctl.h>
#include <unistd.h>

/* Именованные константы примера vendor-устройства (Report ID 3, 4 байта). */
#define HIDRAW_DEFAULT_PATH              "/dev/hidraw0"
#define HIDRAW_REPORT_ID_VENDOR_INPUT    0x01u
#define HIDRAW_REPORT_ID_VENDOR_FEATURE  0x03u
#define HIDRAW_FEATURE_DATA_LEN          4u
#define HIDRAW_FEATURE_BUF_LEN           (1u + HIDRAW_FEATURE_DATA_LEN)
#define HIDRAW_INPUT_BUF_LEN             64u

/* Битовые поля первого байта vendor input-отчёта (после Report ID). */
#define HIDRAW_INPUT_STATE_MASK          0x07u  /* биты 0..2: состояние/кнопки */
#define HIDRAW_INPUT_STATE_SHIFT         0u
#define HIDRAW_INPUT_MODE_MASK           0x1Fu  /* биты 3..7: режим */
#define HIDRAW_INPUT_MODE_SHIFT          3u

#define HIDRAW_EXIT_OK                   0
#define HIDRAW_EXIT_ERROR                1
#define HIDRAW_EXIT_USAGE                2

/* Разобранный vendor input-отчёт: ID + 4 байта данных. */
struct vendor_input_report {
    uint8_t report_id;
    uint8_t flags;
    uint8_t counter;
    uint8_t value_lo;
    uint8_t value_hi;
};

/* Разбор буфера input-отчёта. Возвращает 1, если буфер похож на vendor ID 1. */
static int parse_vendor_input(const uint8_t *buf, ssize_t len,
                              struct vendor_input_report *out)
{
    const ssize_t min_len = (ssize_t)(1u + HIDRAW_FEATURE_DATA_LEN);

    if (out == NULL || buf == NULL || len < min_len) {
        return 0;
    }
    if (buf[0] != HIDRAW_REPORT_ID_VENDOR_INPUT) {
        return 0;
    }

    out->report_id = buf[0];
    out->flags = buf[1];
    out->counter = buf[2];
    out->value_lo = buf[3];
    out->value_hi = buf[4];
    return 1;
}

/* Печать hex-буфера. */
static void print_hex(const char *label, const uint8_t *buf, size_t len)
{
    size_t i;

    printf("%s (%zu байт):", label, len);
    for (i = 0; i < len; i++) {
        printf(" %02x", (unsigned)buf[i]);
    }
    printf("\n");
}

/* Чтение и печать сведений об устройстве и report descriptor. */
static int print_device_info(int fd)
{
    struct hidraw_devinfo info;
    int desc_size = 0;
    struct hidraw_report_descriptor rdesc;
    int rc;

    memset(&info, 0, sizeof(info));
    rc = ioctl(fd, HIDIOCGRAWINFO, &info);
    if (rc < 0) {
        fprintf(stderr, "HIDIOCGRAWINFO: %s\n", strerror(errno));
    } else {
        printf("VID=0x%04x PID=0x%04x bustype=%u\n",
               (unsigned)(uint16_t)info.vendor,
               (unsigned)(uint16_t)info.product,
               (unsigned)info.bustype);
    }

    rc = ioctl(fd, HIDIOCGRDESCSIZE, &desc_size);
    if (rc < 0) {
        fprintf(stderr, "HIDIOCGRDESCSIZE: %s\n", strerror(errno));
        return -1;
    }
    printf("report descriptor size: %d байт\n", desc_size);

    if (desc_size <= 0 || desc_size > (int)sizeof(rdesc.value)) {
        fprintf(stderr, "некорректная длина report descriptor: %d\n", desc_size);
        return -1;
    }

    memset(&rdesc, 0, sizeof(rdesc));
    rdesc.size = (uint32_t)desc_size;
    rc = ioctl(fd, HIDIOCGRDESC, &rdesc);
    if (rc < 0) {
        fprintf(stderr, "HIDIOCGRDESC: %s\n", strerror(errno));
        return -1;
    }
    print_hex("report descriptor", rdesc.value, (size_t)rdesc.size);
    return 0;
}

/* Чтение одного input-отчёта (неблокирующий fd). */
static int read_input_report(int fd)
{
    uint8_t report[HIDRAW_INPUT_BUF_LEN];
    ssize_t n;
    struct vendor_input_report vendor;

    memset(report, 0, sizeof(report));
    n = read(fd, report, sizeof(report));
    if (n < 0) {
        if (errno == EAGAIN || errno == EWOULDBLOCK) {
            printf("input report: данных пока нет (EAGAIN, штатный NAK)\n");
            return 0;
        }
        fprintf(stderr, "read: %s\n", strerror(errno));
        return -1;
    }
    if (n == 0) {
        fprintf(stderr, "read: устройство отключено (0 байт)\n");
        return -1;
    }

    print_hex("input report", report, (size_t)n);

    if (parse_vendor_input(report, n, &vendor) != 0) {
        uint8_t state = (uint8_t)((vendor.flags & HIDRAW_INPUT_STATE_MASK)
                                  >> HIDRAW_INPUT_STATE_SHIFT);
        uint8_t mode = (uint8_t)((vendor.flags & HIDRAW_INPUT_MODE_MASK)
                                 >> HIDRAW_INPUT_MODE_SHIFT);
        uint16_t value = (uint16_t)(((uint16_t)vendor.value_hi << 8)
                                    | (uint16_t)vendor.value_lo);
        printf("vendor input: id=%u state=%u mode=%u counter=%u value=%u\n",
               (unsigned)vendor.report_id,
               (unsigned)state,
               (unsigned)mode,
               (unsigned)vendor.counter,
               (unsigned)value);
    } else {
        printf("input report: формат не vendor ID %u; первые байты: "
               "0x%02x 0x%02x\n",
               (unsigned)HIDRAW_REPORT_ID_VENDOR_INPUT,
               (unsigned)report[0],
               (unsigned)(n > 1 ? report[1] : 0u));
    }
    return 0;
}

/* Пример GET/SET feature-отчёта vendor-устройства (Report ID 3, 4 байта). */
static int demo_feature_report(int fd)
{
    uint8_t buf[HIDRAW_FEATURE_BUF_LEN];
    int rc;

    memset(buf, 0, sizeof(buf));
    buf[0] = HIDRAW_REPORT_ID_VENDOR_FEATURE;  /* [0] всегда Report ID */
    rc = ioctl(fd, HIDIOCGFEATURE(sizeof(buf)), buf);
    if (rc < 0) {
        fprintf(stderr, "HIDIOCGFEATURE: %s\n", strerror(errno));
        return -1;
    }
    print_hex("feature (GET)", buf, (size_t)rc);

    /* SET: тот же Report ID 3; данные 0x10 0x20 0x30 0x40. */
    buf[0] = HIDRAW_REPORT_ID_VENDOR_FEATURE;
    buf[1] = 0x10u;
    buf[2] = 0x20u;
    buf[3] = 0x30u;
    buf[4] = 0x40u;
    rc = ioctl(fd, HIDIOCSFEATURE(sizeof(buf)), buf);
    if (rc < 0) {
        fprintf(stderr, "HIDIOCSFEATURE: %s\n", strerror(errno));
        return -1;
    }
    printf("feature (SET): отправлено %zu байт\n", sizeof(buf));
    return 0;
}

int main(int argc, char **argv)
{
    const char *path = HIDRAW_DEFAULT_PATH;
    int do_feature = 0;
    int fd;
    int rc = HIDRAW_EXIT_OK;
    int i;

    for (i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--feature") == 0) {
            do_feature = 1;
        } else if (strcmp(argv[i], "-h") == 0 || strcmp(argv[i], "--help") == 0) {
            printf("Usage: %s [/dev/hidrawN] [--feature]\n", argv[0]);
            return HIDRAW_EXIT_OK;
        } else if (argv[i][0] == '-') {
            fprintf(stderr, "неизвестный параметр: %s\n", argv[i]);
            printf("Usage: %s [/dev/hidrawN] [--feature]\n", argv[0]);
            return HIDRAW_EXIT_USAGE;
        } else {
            path = argv[i];
        }
    }

    fd = open(path, O_RDWR | O_NONBLOCK);
    if (fd < 0) {
        fprintf(stderr, "open %s: %s\n", path, strerror(errno));
        return HIDRAW_EXIT_ERROR;
    }

    if (print_device_info(fd) != 0) {
        rc = HIDRAW_EXIT_ERROR;
    }
    if (rc == HIDRAW_EXIT_OK && read_input_report(fd) != 0) {
        rc = HIDRAW_EXIT_ERROR;
    }
    if (rc == HIDRAW_EXIT_OK && do_feature != 0) {
        if (demo_feature_report(fd) != 0) {
            rc = HIDRAW_EXIT_ERROR;
        }
    }

    if (close(fd) < 0) {
        fprintf(stderr, "close: %s\n", strerror(errno));
        rc = HIDRAW_EXIT_ERROR;
    }
    return rc;
}
