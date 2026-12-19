/*
 * libusb-hid-example.c — минимальная утилита libusb-1.0 для USB HID.
 *
 * Что делает:
 *   1) находит устройство по VID:PID;
 *   2) находит HID-интерфейс и interrupt IN endpoint в configuration descriptor;
 *   3) при необходимости отсоединяет kernel-драйвер (usbhid) и делает claim;
 *   4) запрашивает report descriptor: GET_DESCRIPTOR (0x81, 0x06, 0x2200);
 *   5) отправляет SET_IDLE (0x21, 0x0A, wValue=0x0000, wLength=0);
 *   6) читает один interrupt IN пакет через libusb_interrupt_transfer и печатает hex;
 *   7) освобождает интерфейс и возвращает kernel-драйвер.
 *
 * Сборка (нужен пакет libusb-1.0-dev / libusb-devel):
 *   clang -std=c11 -Wall -Wextra -Wpedantic \
 *       $(pkg-config --cflags libusb-1.0) libusb-hid-example.c \
 *       $(pkg-config --libs libusb-1.0) -o libusb-hid-example
 *
 * Запуск:
 *   ./libusb-hid-example 1234:5678
 *
 * Внимание: после detach интерфейса /dev/hidrawN исчезает; после работы
 * драйвер возвращается через libusb_attach_kernel_driver(). Не запускайте
 * одновременно с hidraw/hidapi на том же интерфейсе.
 *
 * Коды возврата: 0 — успех; 1 — ошибка выполнения; 2 — неверное использование.
 */
#include <errno.h>
#include <libusb.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

/* Идентификаторы примера (замените на VID/PID своего устройства). */
#define HID_DEFAULT_VID                  0x1234u
#define HID_DEFAULT_PID                  0x5678u

/* HID-запросы и поля setup-пакета (USB HID 1.11, §7.2; USB 2.0, §9.4). */
#define HID_BM_REQUEST_TYPE_STANDARD_IFACE_IN   0x81u
#define HID_BM_REQUEST_TYPE_CLASS_IFACE_OUT     0x21u
#define HID_REQ_GET_DESCRIPTOR                  0x06u
#define HID_REQ_SET_IDLE                        0x0Au
#define HID_DESC_TYPE_REPORT                    0x22u
#define HID_WVALUE_REPORT_DESC                  ((uint16_t)((uint16_t)HID_DESC_TYPE_REPORT << 8u))
#define HID_REPORT_DESC_INDEX                   0x00u
#define HID_SET_IDLE_WVALUE                     0x0000u  /* duration=0, ReportID=0 */
#define HID_SET_IDLE_WLENGTH                    0x0000u

/* Размеры буферов и таймаут. */
#define HID_REPORT_DESC_MAX_LEN                 256u
#define HID_INTERRUPT_BUF_LEN                   64u
#define HID_TRANSFER_TIMEOUT_MS                 1000u

/* Коды возврата. */
#define HID_EXIT_OK                             0
#define HID_EXIT_ERROR                          1
#define HID_EXIT_USAGE                          2

/* Найденный интерфейс и interrupt IN endpoint. */
struct hid_endpoint {
    int interface_number;
    uint8_t endpoint_address;
    uint16_t max_packet_size;
};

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

/* Поиск первого HID-интерфейса с interrupt IN endpoint. */
static int find_hid_endpoint(libusb_device *usb_dev, struct hid_endpoint *out)
{
    struct libusb_config_descriptor *config = NULL;
    int rc;
    uint8_t i;
    uint8_t j;
    uint8_t k;

    rc = libusb_get_active_config_descriptor(usb_dev, &config);
    if (rc != 0) {
        fprintf(stderr, "libusb_get_active_config_descriptor: %s\n",
                libusb_error_name(rc));
        return -1;
    }

    for (i = 0; i < config->bNumInterfaces; i++) {
        const struct libusb_interface *iface = &config->interface[i];
        for (j = 0; j < iface->num_altsetting; j++) {
            const struct libusb_interface_descriptor *alt = &iface->altsetting[j];
            if (alt->bInterfaceClass != LIBUSB_CLASS_HID) {
                continue;
            }
            for (k = 0; k < alt->bNumEndpoints; k++) {
                const struct libusb_endpoint_descriptor *ep = &alt->endpoint[k];
                uint8_t transfer_type = (uint8_t)(ep->bmAttributes
                                                  & LIBUSB_TRANSFER_TYPE_MASK);
                if (transfer_type == LIBUSB_TRANSFER_TYPE_INTERRUPT
                    && (ep->bEndpointAddress & LIBUSB_ENDPOINT_IN) != 0u) {
                    out->interface_number = (int)alt->bInterfaceNumber;
                    out->endpoint_address = ep->bEndpointAddress;
                    out->max_packet_size = ep->wMaxPacketSize;
                    libusb_free_config_descriptor(config);
                    return 0;
                }
            }
        }
    }

    libusb_free_config_descriptor(config);
    fprintf(stderr, "HID-интерфейс с interrupt IN endpoint не найден\n");
    return -1;
}

/* GET_DESCRIPTOR (Report) через EP0. */
static int get_report_descriptor(libusb_device_handle *dev, int iface,
                                 uint8_t *buf, uint16_t buf_len)
{
    int rc;

    rc = libusb_control_transfer(
        dev,
        (uint8_t)HID_BM_REQUEST_TYPE_STANDARD_IFACE_IN,
        (uint8_t)HID_REQ_GET_DESCRIPTOR,
        HID_WVALUE_REPORT_DESC,
        (uint16_t)iface,
        (unsigned char *)buf,
        buf_len,
        HID_TRANSFER_TIMEOUT_MS);
    if (rc < 0) {
        fprintf(stderr, "GET_DESCRIPTOR(Report): %s\n", libusb_error_name(rc));
        return -1;
    }
    print_hex("report descriptor", buf, (size_t)rc);
    return rc;
}

/* SET_IDLE: duration=0, Report ID=0 (все отчёты интерфейса). */
static int set_idle(libusb_device_handle *dev, int iface)
{
    int rc;

    rc = libusb_control_transfer(
        dev,
        (uint8_t)HID_BM_REQUEST_TYPE_CLASS_IFACE_OUT,
        (uint8_t)HID_REQ_SET_IDLE,
        HID_SET_IDLE_WVALUE,
        (uint16_t)iface,
        NULL,
        HID_SET_IDLE_WLENGTH,
        HID_TRANSFER_TIMEOUT_MS);
    if (rc < 0) {
        fprintf(stderr, "SET_IDLE: %s\n", libusb_error_name(rc));
        return -1;
    }
    return 0;
}

/* Чтение одного interrupt IN пакета. */
static int read_interrupt_in(libusb_device_handle *dev, uint8_t endpoint,
                             uint16_t max_packet_size)
{
    uint8_t buf[HID_INTERRUPT_BUF_LEN];
    int transferred = 0;
    int length;
    int rc;

    length = (int)max_packet_size;
    if (length <= 0 || length > (int)sizeof(buf)) {
        length = (int)sizeof(buf);
    }

    memset(buf, 0, sizeof(buf));
    rc = libusb_interrupt_transfer(dev, endpoint, buf, length,
                                   &transferred, HID_TRANSFER_TIMEOUT_MS);
    if (rc == LIBUSB_ERROR_TIMEOUT) {
        printf("interrupt IN: таймаут (нет данных, штатный NAK)\n");
        return 0;
    }
    if (rc != 0) {
        fprintf(stderr, "libusb_interrupt_transfer: %s\n", libusb_error_name(rc));
        return -1;
    }
    if (transferred <= 0) {
        printf("interrupt IN: пустой пакет (ZLP)\n");
        return 0;
    }

    print_hex("interrupt IN", buf, (size_t)transferred);
    return 0;
}

int main(int argc, char **argv)
{
    unsigned int vid = HID_DEFAULT_VID;
    unsigned int pid = HID_DEFAULT_PID;
    libusb_context *ctx = NULL;
    libusb_device_handle *dev = NULL;
    libusb_device *usb_dev;
    struct hid_endpoint ep;
    int detached = 0;
    int claimed = 0;
    int rc;
    int exit_code = HID_EXIT_OK;

    if (argc > 2) {
        fprintf(stderr, "Usage: %s [VID:PID]\n", argv[0]);
        return HID_EXIT_USAGE;
    }
    if (argc == 2) {
        if (strcmp(argv[1], "-h") == 0 || strcmp(argv[1], "--help") == 0) {
            printf("Usage: %s [VID:PID]\n", argv[0]);
            return HID_EXIT_OK;
        }
        if (sscanf(argv[1], "%x:%x", &vid, &pid) != 2
            || vid > 0xFFFFu || pid > 0xFFFFu) {
            fprintf(stderr, "неверный VID:PID: %s (ожидается, например, 1234:5678)\n",
                    argv[1]);
            return HID_EXIT_USAGE;
        }
    }

    rc = libusb_init(&ctx);
    if (rc != 0) {
        fprintf(stderr, "libusb_init: %s\n", libusb_error_name(rc));
        return HID_EXIT_ERROR;
    }

    dev = libusb_open_device_with_vid_pid(ctx, (uint16_t)vid, (uint16_t)pid);
    if (dev == NULL) {
        fprintf(stderr, "устройство %04x:%04x не найдено или нет прав\n",
                vid, pid);
        libusb_exit(ctx);
        return HID_EXIT_ERROR;
    }

    usb_dev = libusb_get_device(dev);
    if (find_hid_endpoint(usb_dev, &ep) != 0) {
        libusb_close(dev);
        libusb_exit(ctx);
        return HID_EXIT_ERROR;
    }

    printf("интерфейс %d, endpoint 0x%02x, wMaxPacketSize %u\n",
           ep.interface_number,
           (unsigned)ep.endpoint_address,
           (unsigned)ep.max_packet_size);

    rc = libusb_kernel_driver_active(dev, ep.interface_number);
    if (rc == 1) {
        rc = libusb_detach_kernel_driver(dev, ep.interface_number);
        if (rc != 0) {
            fprintf(stderr, "libusb_detach_kernel_driver: %s\n",
                    libusb_error_name(rc));
            libusb_close(dev);
            libusb_exit(ctx);
            return HID_EXIT_ERROR;
        }
        detached = 1;
    } else if (rc < 0) {
        fprintf(stderr, "libusb_kernel_driver_active: %s\n", libusb_error_name(rc));
        libusb_close(dev);
        libusb_exit(ctx);
        return HID_EXIT_ERROR;
    }

    rc = libusb_claim_interface(dev, ep.interface_number);
    if (rc != 0) {
        fprintf(stderr, "libusb_claim_interface: %s\n", libusb_error_name(rc));
        if (detached != 0) {
            (void)libusb_attach_kernel_driver(dev, ep.interface_number);
        }
        libusb_close(dev);
        libusb_exit(ctx);
        return HID_EXIT_ERROR;
    }
    claimed = 1;

    {
        uint8_t desc[HID_REPORT_DESC_MAX_LEN];
        memset(desc, 0, sizeof(desc));
        if (get_report_descriptor(dev, ep.interface_number,
                                  desc, (uint16_t)sizeof(desc)) < 0) {
            exit_code = HID_EXIT_ERROR;
        }
    }

    if (exit_code == HID_EXIT_OK && set_idle(dev, ep.interface_number) != 0) {
        exit_code = HID_EXIT_ERROR;
    }

    if (exit_code == HID_EXIT_OK
        && read_interrupt_in(dev, ep.endpoint_address, ep.max_packet_size) != 0) {
        exit_code = HID_EXIT_ERROR;
    }

    if (claimed != 0) {
        rc = libusb_release_interface(dev, ep.interface_number);
        if (rc != 0) {
            fprintf(stderr, "libusb_release_interface: %s\n",
                    libusb_error_name(rc));
            exit_code = HID_EXIT_ERROR;
        }
    }
    if (detached != 0) {
        rc = libusb_attach_kernel_driver(dev, ep.interface_number);
        if (rc != 0 && rc != LIBUSB_ERROR_NOT_FOUND) {
            fprintf(stderr, "libusb_attach_kernel_driver: %s\n",
                    libusb_error_name(rc));
            exit_code = HID_EXIT_ERROR;
        }
    }

    libusb_close(dev);
    libusb_exit(ctx);
    return exit_code;
}
