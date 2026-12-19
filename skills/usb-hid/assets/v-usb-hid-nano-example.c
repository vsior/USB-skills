/*
 * v-usb-hid-nano-example.c — минимальный оригинальный скелет V-USB HID
 * для ATmega328PB (Arduino Nano v3.0), boot-клавиатура.
 *
 * Требует:
 *   - исходников usbdrv/ и usbconfig.h выбранной версии V-USB
 *     (см. пример в v-usb-usbconfig-nano.h);
 *   - hid-common.h (константы HID);
 *   - аппаратной доработки: D+ на PD2/INT0, D− на PD4, pull-up 1.5 кОм
 *     с D− на 3.3 В, стабилитроны 3.6 В, кварц 16 МГц, отключение USB-UART моста.
 *
 * ВНИМАНИЕ:
 *   - это НЕ полный проект: нет сборки, компоновки и прошивки;
 *   - имена и сигнатуры V-USB (usbFunctionSetup, usbFunctionWrite,
 *     usbFunctionDescriptor, USB_NO_MSG, usbRequest_t) зависят от версии —
 *     сверить с usbdrv.h/usbconfig.h выбранной версии;
 *   - прошивка/erase/fuse — только с явным подтверждением пользователя;
 *   - не копировать сторонние примеры V-USB; код ниже — самостоятельный скелет.
 *
 * Ограничения low-speed (USB 1.1, 1.5 Мбит/с):
 *   - только control и interrupt; wMaxPacketSize <= 8 байт;
 *   - bInterval для low-speed обычно 10–255 мс (сверять USB 2.0);
 *   - usbPoll() вызывать часто; без длинных ISR и delay();
 *   - LED-отчёт клавиатуры идёт через control SET_REPORT + usbFunctionWrite,
 *     а не через interrupt OUT.
 *
 * Дескрипторы устройства/конфигурации/endpoint формирует V-USB по usbconfig.h:
 *   bcdUSB 0x0110, bMaxPacketSize0 8, bInterfaceClass 0x03 (HID),
 *   SubClass 1 / Protocol 1 (boot keyboard), endpoint 0x81 interrupt,
 *   wMaxPacketSize 8, bInterval 10 (USB_CFG_INTR_POLL_INTERVAL).
 *   Сверять с usbdrv.c/usbconfig.h выбранной версии V-USB.
 *
 * Источники: документация V-USB, datasheet ATmega328PB, USB 2.0 (low-speed),
 * USB HID 1.11/1.12; ../references/arduino-nano-v3.md.
 */
#include <avr/io.h>
#include <avr/interrupt.h>
#include <stdint.h>

#include "usbdrv.h"
#include "hid-common.h"

/* =========================================================================
 * Параметры boot-клавиатуры
 * ========================================================================= */
#define REPORT_LEN_BOOT_KEYBOARD    8u      /* modifiers, reserved, 6 keycodes */
#define REPORT_LEN_OUTPUT_LED       1u      /* 5 LED + 3 padding */
#define LOW_SPEED_MAX_PACKET        8u      /* ограничение low-speed */
#define KEYCODE_NONE                0x00u
#define KEYCODE_A                   0x04u   /* Usage ID 'a' (Keyboard/Keypad) */
#define HID_PROTOCOL_DEFAULT        HID_PROTOCOL_REPORT

/* =========================================================================
 * Report descriptor boot-клавиатуры (63 байта, совпадает с
 * descriptors-keyboard.c и report-descriptor-keyboard.hex).
 * В реальном проекте можно брать массив из descriptors-keyboard.c;
 * здесь компактный самостоятельный вариант для скелета.
 * ========================================================================= */
static const uint8_t hid_report_descriptor[] = {
    0x05u, 0x01u,              /* Usage Page (Generic Desktop) */
    0x09u, 0x06u,              /* Usage (Keyboard) */
    0xA1u, 0x01u,              /* Collection (Application) */
    0x05u, 0x07u,              /* Usage Page (Keyboard/Keypad) */
    0x19u, 0xE0u,              /* Usage Minimum (Left Control) */
    0x29u, 0xE7u,              /* Usage Maximum (Right GUI) */
    0x15u, 0x00u,              /* Logical Minimum (0) */
    0x25u, 0x01u,              /* Logical Maximum (1) */
    0x75u, 0x01u,              /* Report Size (1) */
    0x95u, 0x08u,              /* Report Count (8) */
    0x81u, 0x02u,              /* Input (Data, Var, Abs) */
    0x95u, 0x01u,              /* Report Count (1) */
    0x75u, 0x08u,              /* Report Size (8) */
    0x81u, 0x01u,              /* Input (Constant, Array, Abs) */
    0x05u, 0x08u,              /* Usage Page (LED) */
    0x19u, 0x01u,              /* Usage Minimum (Num Lock) */
    0x29u, 0x05u,              /* Usage Maximum (Kana) */
    0x95u, 0x05u,              /* Report Count (5) */
    0x75u, 0x01u,              /* Report Size (1) */
    0x91u, 0x02u,              /* Output (Data, Var, Abs) */
    0x95u, 0x01u,              /* Report Count (1) */
    0x75u, 0x03u,              /* Report Size (3) */
    0x91u, 0x01u,              /* Output (Constant, Array, Abs) */
    0x95u, 0x06u,              /* Report Count (6) */
    0x75u, 0x08u,              /* Report Size (8) */
    0x15u, 0x00u,              /* Logical Minimum (0) */
    0x25u, 0x65u,              /* Logical Maximum (101) */
    0x05u, 0x07u,              /* Usage Page (Keyboard/Keypad) */
    0x19u, 0x00u,              /* Usage Minimum (0) */
    0x29u, 0x65u,              /* Usage Maximum (101) */
    0x81u, 0x00u,              /* Input (Data, Array, Abs) */
    0xC0u                      /* End Collection */
};

#define HID_REPORT_DESCRIPTOR_LEN (sizeof(hid_report_descriptor))

/* Проверка длины на этапе компиляции: должна совпадать с usbconfig.h. */
_Static_assert(sizeof(hid_report_descriptor) ==
                   USB_CFG_HID_REPORT_DESCRIPTOR_LENGTH,
               "HID report descriptor length mismatch");
_Static_assert(REPORT_LEN_BOOT_KEYBOARD <= LOW_SPEED_MAX_PACKET,
               "boot keyboard report exceeds low-speed packet size");

/* =========================================================================
 * Состояние HID
 * ========================================================================= */
static uint8_t hid_report[REPORT_LEN_BOOT_KEYBOARD]; /* input-отчёт */
static uint8_t hid_led_state;                        /* output LED (1 байт) */
static uint8_t hid_idle_rate;                        /* duration из SET_IDLE */
static uint8_t hid_protocol = HID_PROTOCOL_DEFAULT;  /* boot/report */

/* =========================================================================
 * usbFunctionSetup — классовые запросы HID
 *
 * Возвращаемое значение — число байт для data stage (IN) или 0 для
 * запроса без данных / обработанного статуса; USB_NO_MSG передаёт
 * data stage в usbFunctionWrite (OUT). Для неизвестных запросов не
 * вешать устройство; поведение STALL — по правилам библиотеки
 * (проверить usbdrv.c/usbconfig.h выбранной версии V-USB).
 * ========================================================================= */
usbMsgLen_t usbFunctionSetup(uchar data[8]) {
    usbRequest_t *rq = (usbRequest_t *)data;
    const uint8_t bRequest = rq->bRequest;
    const uint8_t report_type = (uint8_t)(rq->wValue.bytes[1]);
    const uint8_t report_id = (uint8_t)(rq->wValue.bytes[0]);

    switch (bRequest) {
    case HID_REQ_GET_REPORT:
        /* Input report (Report Type 0x01, без Report ID) */
        if (report_type == HID_REPORT_TYPE_INPUT && report_id == 0u) {
            usbMsgPtr = (usbMsgPtr_t)hid_report;
            return (usbMsgLen_t)sizeof(hid_report);
        }
        return 0u; /* неподдерживаемый тип/ID — по правилам V-USB */

    case HID_REQ_GET_IDLE:
        usbMsgPtr = (usbMsgPtr_t)&hid_idle_rate;
        return 1u;

    case HID_REQ_GET_PROTOCOL:
        usbMsgPtr = (usbMsgPtr_t)&hid_protocol;
        return 1u;

    case HID_REQ_SET_REPORT:
        /* Output (LED) через control SET_REPORT -> usbFunctionWrite */
        if (report_type == HID_REPORT_TYPE_OUTPUT && report_id == 0u) {
            return USB_NO_MSG;
        }
        return 0u;

    case HID_REQ_SET_IDLE:
        hid_idle_rate = (uint8_t)(rq->wValue.bytes[1]);
        return 0u;

    case HID_REQ_SET_PROTOCOL:
        /* wValue LSB: 0 — boot, 1 — report (USB HID 1.11 §7.2.6) */
        hid_protocol = (uint8_t)(rq->wValue.bytes[0]);
        return 0u;

    default:
        return 0u;
    }
}

/* =========================================================================
 * usbFunctionWrite — приём output-отчёта (SET_REPORT)
 *
 * Возвращает 1 по завершении приёма отчёта (имена/семантика зависят от
 * версии V-USB — сверить с usbdrv.h).
 * ========================================================================= */
uchar usbFunctionWrite(uchar *data, uchar len) {
    if (len >= REPORT_LEN_OUTPUT_LED && data != 0) {
        hid_led_state = data[0] & 0x1Fu; /* 5 LED-бит */
    }
    return 1u;
}

/* =========================================================================
 * usbFunctionDescriptor — отдача HID (0x21) и report (0x22) дескрипторов
 *
 * В части версий V-USB дескрипторы задаются через USB_CFG_DESCR_PROPS_*
 * (например, USB_DESCR_PROP_LAZY) — проверить, нужна ли эта функция и какие
 * поля usbRequest_t использовать (сверить с выбранной версией usbdrv.h/
 * usbconfig.h). Здесь показана отдача report descriptor 0x22; для 0x21
 * (HID descriptor) вернуть подготовленный HID-дескриптор (6 + 3 байт,
 * bcdHID 0x0111, report 0x22, длина HID_REPORT_DESCRIPTOR_LEN), если
 * библиотека не формирует его сама по USB_CFG_*.
 * ========================================================================= */
static const uint8_t hid_hid_descriptor[] = {
    USB_HID_DESC_LEN,                       /* 09: bLength = 9 */
    USB_DESC_TYPE_HID,                      /* 21: HID */
    USB_U16_LO(USB_HID_BCD_VERSION_1_11),   /* bcdHID LSB */
    USB_U16_HI(USB_HID_BCD_VERSION_1_11),   /* bcdHID MSB */
    USB_HID_COUNTRY_CODE_NONE,              /* bCountryCode = 0 */
    USB_HID_NUM_DESCRIPTORS_1,              /* bNumDescriptors = 1 */
    USB_DESC_TYPE_HID_REPORT,               /* 22: Report */
    (uint8_t)(HID_REPORT_DESCRIPTOR_LEN & 0xFFu),
    (uint8_t)((HID_REPORT_DESCRIPTOR_LEN >> 8) & 0xFFu)
};

usbMsgLen_t usbFunctionDescriptor(usbRequest_t *rq) {
    switch (rq->wValue.bytes[1]) {
    case 0x22u: /* Report descriptor */
        usbMsgPtr = (usbMsgPtr_t)hid_report_descriptor;
        return (usbMsgLen_t)HID_REPORT_DESCRIPTOR_LEN;
    case 0x21u: /* HID descriptor */
        usbMsgPtr = (usbMsgPtr_t)hid_hid_descriptor;
        return (usbMsgLen_t)sizeof(hid_hid_descriptor);
    default:
        return 0u;
    }
}

/* =========================================================================
 * Формирование 8-байтного boot-отчёта клавиатуры
 * ========================================================================= */
static void keyboard_fill_report(uint8_t *report) {
    uint8_t i;
    for (i = 0u; i < REPORT_LEN_BOOT_KEYBOARD; i++) {
        report[i] = 0u;
    }
    report[0] = 0u;          /* modifiers */
    report[1] = 0u;          /* reserved */
    report[2] = KEYCODE_NONE; /* keycode 1; пример: KEYCODE_A при нажатии */
    report[3] = KEYCODE_NONE;
    report[4] = KEYCODE_NONE;
    report[5] = KEYCODE_NONE;
    report[6] = KEYCODE_NONE;
    report[7] = KEYCODE_NONE;
}

/* =========================================================================
 * main — инициализация V-USB и главный цикл
 *
 * Без длинных delay() и блокировок: usbPoll() должен вызываться часто,
 * иначе тайминги low-speed и enumeration сломаются.
 * ========================================================================= */
int main(void) {
    uint8_t report[REPORT_LEN_BOOT_KEYBOARD];
    uint8_t last_report[REPORT_LEN_BOOT_KEYBOARD];
    uint8_t i;

    usbInit();

    /* При наличии управляемого pull-up (1.5 кОм на D−) —
     * usbDeviceConnect()/usbDeviceDisconnect() требуют свободного GPIO +
     * транзистора (не PD2/PD4); см. usbconfig.h. */
    /* usbDeviceConnect(); */

    sei();

    keyboard_fill_report(last_report);

    for (;;) {
        usbPoll();

        keyboard_fill_report(report);
        /* Здесь чтение кнопок/матрицы и заполнение report[2..7];
         * пример с KEYCODE_A не подключается к порту в этом скелете. */

        /* Отправка только при изменении; len <= LOW_SPEED_MAX_PACKET */
        for (i = 0u; i < REPORT_LEN_BOOT_KEYBOARD; i++) {
            if (report[i] != last_report[i]) {
                break;
            }
        }
        if (i < REPORT_LEN_BOOT_KEYBOARD && usbInterruptIsReady()) {
            for (i = 0u; i < REPORT_LEN_BOOT_KEYBOARD; i++) {
                last_report[i] = report[i];
            }
            usbSetInterrupt(report, (uchar)REPORT_LEN_BOOT_KEYBOARD);
        }
    }

    return 0;
}
