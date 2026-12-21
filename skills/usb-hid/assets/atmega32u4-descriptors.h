/*
 * atmega32u4-descriptors.h — оригинальные дескрипторы USB HID boot-клавиатуры
 * для ATmega32U4 (native USB 2.0 full-speed).
 *
 * Устройство:
 *   - bcdUSB 0x0200 (USB 2.0 full-speed);
 *   - bDeviceClass 0 (класс задаётся интерфейсом);
 *   - bMaxPacketSize0 = ATMEGA32U4_EP0_SIZE (пример 64; зависит от стека
 *     и загрузчика — сверить с EP0 и выбранным стеком);
 *   - один интерфейс HID (0x03), boot-клавиатура (SubClass=1, Protocol=1);
 *   - HID descriptor 0x21, report descriptor 0x22 (63 байта);
 *   - interrupt IN endpoint 0x81, wMaxPacketSize = ATMEGA32U4_HID_EP_SIZE
 *     (64 байта; full-speed допускает 1..64, boot-отчёт всегда 8 байт;
 *     можно указать 8, если нужен минимальный пакет);
 *   - bInterval = ATMEGA32U4_HID_INTERVAL_MS (10 мс).
 *
 * ВАЖНО:
 *   - код оригинальный, написан по USB 2.0 и USB HID 1.11; не является
 *     производной от GPL-примеров (в т.ч. AVR-USB-DEV);
 *   - VID/PID — TODO: заменить на собственный/разрешённый (см.
 *     atmega32u4-usb-config.h);
 *   - дескрипторы нейтральны к стеку: это массивы uint8_t и таблица
 *     usb_descriptor_set_t; приведение к структурам LUFA/Arduino — на
 *     стороне выбранного стека (сверить с его документацией);
 *   - на AVR (__AVR__) массивы дескрипторов размещаются во flash через
 *     PROGMEM (<avr/pgmspace.h>): читать их только через pgm_read_byte()/
 *     pgm_read_word()/memcpy_P(), прямое разыменование PROGMEM-указателя
 *     на AVR недопустимо; для host-проверок PROGMEM пуст;
 *   - таблица usb_descriptor_set_t — указатели на дескрипторы (небольшая,
 *     в SRAM); при отдаче дескриптора через EP0 копировать байты из flash
 *     через pgm_read_byte()/memcpy_P() в UEDATX/буфер;
 *   - report descriptor совпадает с report-descriptor-keyboard.hex
 *     (63 байта = 0x3F) и с descriptors-keyboard.c;
 *   - прошивка/erase/запись fuse — только с подтверждением пользователя.
 *
 * Источники: USB 2.0/3.x §9, USB HID 1.11/1.12 §6, USB HID Usage Tables,
 * datasheet ATmega32U4, ../references/hid-descriptors.md,
 * ../references/report-descriptor.md, ../references/atmega32u4.md.
 */
#ifndef ATMEGA32U4_DESCRIPTORS_H
#define ATMEGA32U4_DESCRIPTORS_H

#include <stdint.h>

#if defined(__AVR__)
#include <avr/pgmspace.h>
#define ATMEGA32U4_DESC_PROGMEM         PROGMEM
#else
#define ATMEGA32U4_DESC_PROGMEM         /* host-проверка: без avr-libc */
#endif

#include "hid-common.h"
#include "atmega32u4-usb-config.h"

/* Переносимая проверка на этапе компиляции для C11 и C++11. */
#ifdef __cplusplus
#define ATMEGA32U4_STATIC_ASSERT(cond, msg)     static_assert((cond), msg)
#elif defined(__STDC_VERSION__) && (__STDC_VERSION__ >= 201112L)
#define ATMEGA32U4_STATIC_ASSERT(cond, msg)     _Static_assert((cond), msg)
#else
#define ATMEGA32U4_STATIC_ASSERT(cond, msg)
#endif

/* Подавление предупреждения о неиспользуемых static const в заголовке. */
#if defined(__GNUC__) || defined(__clang__)
#define ATMEGA32U4_DESC_UNUSED          __attribute__((unused))
#else
#define ATMEGA32U4_DESC_UNUSED
#endif

/* =========================================================================
 * Device descriptor (18 байт)
 * ========================================================================= */
static const uint8_t atmega32u4_hid_device_desc[] ATMEGA32U4_DESC_UNUSED
    ATMEGA32U4_DESC_PROGMEM = {
    USB_DEVICE_DESC_LEN,                        /* bLength = 18 */
    USB_DESC_TYPE_DEVICE,                       /* bDescriptorType = 0x01 */
    USB_U16_LO(USB_BCD_USB_2_0),                /* bcdUSB LSB = 0x00 */
    USB_U16_HI(USB_BCD_USB_2_0),                /* bcdUSB MSB = 0x02 (USB 2.0) */
    USB_DEVICE_CLASS_PER_INTERFACE,             /* bDeviceClass = 0 */
    USB_DEVICE_SUBCLASS_NONE,                   /* bDeviceSubClass = 0 */
    USB_DEVICE_PROTOCOL_NONE,                   /* bDeviceProtocol = 0 */
    ATMEGA32U4_EP0_SIZE,                        /* bMaxPacketSize0 = 64 (сверить) */
    USB_U16_LO(ATMEGA32U4_USB_VID),             /* idVendor LSB */
    USB_U16_HI(ATMEGA32U4_USB_VID),             /* idVendor MSB */
    USB_U16_LO(ATMEGA32U4_USB_PID),             /* idProduct LSB */
    USB_U16_HI(ATMEGA32U4_USB_PID),             /* idProduct MSB */
    USB_U16_LO(USB_BCD_DEVICE_1_00),            /* bcdDevice LSB = 0x00 */
    USB_U16_HI(USB_BCD_DEVICE_1_00),            /* bcdDevice MSB = 0x01 */
    USB_STRING_INDEX_MANUFACTURER,              /* iManufacturer = 1 */
    USB_STRING_INDEX_PRODUCT,                   /* iProduct = 2 */
    USB_STRING_INDEX_SERIAL,                    /* iSerialNumber = 3 */
    USB_CONFIG_NUM_CONFIGURATIONS_1             /* bNumConfigurations = 1 */
};

/* =========================================================================
 * Report descriptor boot-клавиатуры (63 байта = 0x3F)
 *
 * Input:  8 байт (8 модификаторов, reserved, 6 keycodes)
 * Output: 1 байт (5 LED + 3 padding)
 * Совпадает с report-descriptor-keyboard.hex.
 * ========================================================================= */
static const uint8_t atmega32u4_hid_report_desc[] ATMEGA32U4_DESC_UNUSED
    ATMEGA32U4_DESC_PROGMEM = {
    HID_ITEM_USAGE_PAGE, HID_USAGE_PAGE_GENERIC_DESKTOP,       /* 05 01 */
    HID_ITEM_USAGE, HID_USAGE_KEYBOARD,                        /* 09 06 */
    HID_ITEM_COLLECTION, HID_COLLECTION_APPLICATION,           /* A1 01 */

    HID_ITEM_USAGE_PAGE, HID_USAGE_PAGE_KEYBOARD_KEYPAD,       /* 05 07 */
    HID_ITEM_USAGE_MIN, HID_USAGE_KEY_LEFT_CONTROL,            /* 19 E0 */
    HID_ITEM_USAGE_MAX, HID_USAGE_KEY_RIGHT_GUI,               /* 29 E7 */
    HID_ITEM_LOGICAL_MIN, HID_LOGICAL_MIN_ZERO,                /* 15 00 */
    HID_ITEM_LOGICAL_MAX_1B, HID_LOGICAL_MAX_ONE,              /* 25 01 */
    HID_ITEM_REPORT_SIZE, HID_REPORT_SIZE_1,                   /* 75 01 */
    HID_ITEM_REPORT_COUNT, HID_REPORT_COUNT_8,                 /* 95 08 */
    HID_ITEM_INPUT, HID_MAIN_FLAG_DATA_VAR_ABS,                /* 81 02 */

    HID_ITEM_REPORT_COUNT, HID_REPORT_COUNT_1,                 /* 95 01 */
    HID_ITEM_REPORT_SIZE, HID_REPORT_SIZE_8,                   /* 75 08 */
    HID_ITEM_INPUT, HID_MAIN_FLAG_CONST_ARRAY_ABS,             /* 81 01 */

    HID_ITEM_USAGE_PAGE, HID_USAGE_PAGE_LED,                   /* 05 08 */
    HID_ITEM_USAGE_MIN, HID_USAGE_LED_NUM_LOCK,                /* 19 01 */
    HID_ITEM_USAGE_MAX, HID_USAGE_LED_KANA,                    /* 29 05 */
    HID_ITEM_REPORT_COUNT, HID_REPORT_COUNT_5,                 /* 95 05 */
    HID_ITEM_REPORT_SIZE, HID_REPORT_SIZE_1,                   /* 75 01 */
    HID_ITEM_OUTPUT, HID_MAIN_FLAG_DATA_VAR_ABS,               /* 91 02 */
    HID_ITEM_REPORT_COUNT, HID_REPORT_COUNT_1,                 /* 95 01 */
    HID_ITEM_REPORT_SIZE, HID_REPORT_SIZE_3,                   /* 75 03 */
    HID_ITEM_OUTPUT, HID_MAIN_FLAG_CONST_ARRAY_ABS,            /* 91 01 */

    HID_ITEM_REPORT_COUNT, HID_REPORT_COUNT_6,                 /* 95 06 */
    HID_ITEM_REPORT_SIZE, HID_REPORT_SIZE_8,                   /* 75 08 */
    HID_ITEM_LOGICAL_MIN, HID_LOGICAL_MIN_ZERO,                /* 15 00 */
    HID_ITEM_LOGICAL_MAX_1B, HID_LOGICAL_MAX_KEYBOARD_BOOT,    /* 25 65 */
    HID_ITEM_USAGE_PAGE, HID_USAGE_PAGE_KEYBOARD_KEYPAD,       /* 05 07 */
    HID_ITEM_USAGE_MIN, 0x00u,                                 /* 19 00 */
    HID_ITEM_USAGE_MAX, HID_USAGE_KEY_MAX_BOOT,                /* 29 65 */
    HID_ITEM_INPUT, HID_MAIN_FLAG_DATA_ARRAY_ABS,              /* 81 00 */

    HID_ITEM_END_COLLECTION                                   /* C0 */
};

/* =========================================================================
 * Configuration descriptor (34 байта = 0x22):
 * config (9) + interface (9) + HID (9) + endpoint (7).
 * ========================================================================= */
#define ATMEGA32U4_CONFIG_TOTAL_LEN \
    (USB_CONFIGURATION_DESC_LEN + USB_INTERFACE_DESC_LEN + \
     USB_HID_DESC_LEN + USB_ENDPOINT_DESC_LEN)

static const uint8_t atmega32u4_hid_config_desc[] ATMEGA32U4_DESC_UNUSED
    ATMEGA32U4_DESC_PROGMEM = {
    /* Configuration descriptor */
    USB_CONFIGURATION_DESC_LEN,                 /* 09: bLength */
    USB_DESC_TYPE_CONFIGURATION,                /* 02: CONFIGURATION */
    USB_U16_LO(ATMEGA32U4_CONFIG_TOTAL_LEN),    /* 22: wTotalLength LSB = 34 */
    USB_U16_HI(ATMEGA32U4_CONFIG_TOTAL_LEN),    /* 00: wTotalLength MSB = 0 */
    USB_CONFIG_NUM_INTERFACES_1,                /* 01: bNumInterfaces = 1 */
    USB_CONFIG_VALUE_1,                         /* 01: bConfigurationValue = 1 */
    USB_STRING_INDEX_NONE,                      /* 00: iConfiguration = 0 */
    USB_CONFIG_ATTR_BUS_POWERED,                /* 80: bus-powered, без wakeup */
    USB_CONFIG_BMAXPOWER_100MA,                 /* 32: 100 мА (0x32 * 2) */

    /* Interface descriptor: HID boot keyboard */
    USB_INTERFACE_DESC_LEN,                     /* 09: bLength */
    USB_DESC_TYPE_INTERFACE,                    /* 04: INTERFACE */
    USB_INTERFACE_NUMBER_0,                     /* 00: bInterfaceNumber = 0 */
    USB_INTERFACE_ALTERNATE_0,                  /* 00: bAlternateSetting = 0 */
    USB_CONFIG_NUM_ENDPOINTS_1,                 /* 01: bNumEndpoints = 1 */
    USB_CLASS_HID,                              /* 03: bInterfaceClass = HID */
    USB_HID_SUBCLASS_BOOT,                      /* 01: boot */
    USB_HID_IFACE_PROTOCOL_KEYBOARD,            /* 01: keyboard */
    USB_STRING_INDEX_NONE,                      /* 00: iInterface = 0 */

    /* HID descriptor (0x21): Report descriptor, 63 байта */
    USB_HID_DESC_LEN,                           /* 09: bLength */
    USB_DESC_TYPE_HID,                          /* 21: HID */
    USB_U16_LO(USB_HID_BCD_VERSION_1_11),       /* 11: bcdHID LSB */
    USB_U16_HI(USB_HID_BCD_VERSION_1_11),       /* 01: bcdHID MSB (HID 1.11) */
    USB_HID_COUNTRY_CODE_NONE,                  /* 00: bCountryCode = 0 */
    USB_HID_NUM_DESCRIPTORS_1,                  /* 01: bNumDescriptors = 1 */
    USB_DESC_TYPE_HID_REPORT,                   /* 22: Report */
    USB_U16_LO(sizeof(atmega32u4_hid_report_desc)), /* 3F: wDescriptorLength = 63 */
    USB_U16_HI(sizeof(atmega32u4_hid_report_desc)), /* 00 */

    /* Endpoint descriptor: interrupt IN, 64 байта, интервал 10 мс */
    USB_ENDPOINT_DESC_LEN,                      /* 07: bLength */
    USB_DESC_TYPE_ENDPOINT,                     /* 05: ENDPOINT */
    (uint8_t)(USB_EP_DIR_IN | USB_EP_NUM_1),    /* 81: EP1 IN */
    USB_EP_ATTR_INTERRUPT,                      /* 03: Interrupt */
    USB_U16_LO(ATMEGA32U4_HID_EP_SIZE),         /* 40: wMaxPacketSize = 64 */
    USB_U16_HI(ATMEGA32U4_HID_EP_SIZE),         /* 00 */
    ATMEGA32U4_HID_INTERVAL_MS                  /* 0A: bInterval = 10 мс */
};

/* =========================================================================
 * String descriptors (0 — язык, 1 — производитель, 2 — продукт, 3 — серия)
 * ========================================================================= */
static const uint8_t atmega32u4_hid_string_lang_desc[] ATMEGA32U4_DESC_UNUSED
    ATMEGA32U4_DESC_PROGMEM = {
    0x04u,                                      /* bLength = 4 */
    USB_DESC_TYPE_STRING,                       /* 03: STRING */
    USB_U16_LO(USB_LANGID_ENGLISH_US),          /* 09 */
    USB_U16_HI(USB_LANGID_ENGLISH_US)           /* 04: 0x0409 */
};

static const uint8_t atmega32u4_hid_string_manufacturer_desc[] ATMEGA32U4_DESC_UNUSED
    ATMEGA32U4_DESC_PROGMEM = {
    USB_STRING_DESC_LEN(4),                     /* 0A: 2 + 4*2 */
    USB_DESC_TYPE_STRING,                       /* 03: STRING */
    0x41u, 0x00u,                               /* 'A' */
    0x43u, 0x00u,                               /* 'C' */
    0x4Du, 0x00u,                               /* 'M' */
    0x45u, 0x00u                                /* 'E' */
};

static const uint8_t atmega32u4_hid_string_product_desc[] ATMEGA32U4_DESC_UNUSED
    ATMEGA32U4_DESC_PROGMEM = {
    USB_STRING_DESC_LEN(18),                    /* 26: 2 + 18*2 */
    USB_DESC_TYPE_STRING,                       /* 03: STRING */
    0x41u, 0x00u, 0x54u, 0x00u, 0x6Du, 0x00u,   /* "ATm" */
    0x65u, 0x00u, 0x67u, 0x00u, 0x61u, 0x00u,   /* "ega" */
    0x33u, 0x00u, 0x32u, 0x00u, 0x55u, 0x00u,   /* "32U" */
    0x34u, 0x00u,                               /* "4" */
    0x20u, 0x00u,                               /* ' ' */
    0x48u, 0x00u, 0x49u, 0x00u, 0x44u, 0x00u,   /* "HID" */
    0x20u, 0x00u,                               /* ' ' */
    0x4Bu, 0x00u, 0x62u, 0x00u, 0x64u, 0x00u    /* "Kbd" */
};

static const uint8_t atmega32u4_hid_string_serial_desc[] ATMEGA32U4_DESC_UNUSED
    ATMEGA32U4_DESC_PROGMEM = {
    USB_STRING_DESC_LEN(4),                     /* 0A: 2 + 4*2 */
    USB_DESC_TYPE_STRING,                       /* 03: STRING */
    0x30u, 0x00u, 0x30u, 0x00u,                 /* "00" */
    0x30u, 0x00u, 0x31u, 0x00u                  /* "01" */
};

/* =========================================================================
 * Проверки согласованности на этапе компиляции (C11)
 * ========================================================================= */
ATMEGA32U4_STATIC_ASSERT(sizeof(atmega32u4_hid_device_desc) == USB_DEVICE_DESC_LEN,
                         "ATmega32U4: device descriptor length mismatch");
ATMEGA32U4_STATIC_ASSERT(sizeof(atmega32u4_hid_config_desc) == ATMEGA32U4_CONFIG_TOTAL_LEN,
                         "ATmega32U4: configuration wTotalLength mismatch");
ATMEGA32U4_STATIC_ASSERT(sizeof(atmega32u4_hid_config_desc) == 34u,
                         "ATmega32U4: expected 34-byte configuration descriptor");
ATMEGA32U4_STATIC_ASSERT(sizeof(atmega32u4_hid_report_desc) == 63u,
                         "ATmega32U4: report descriptor length must be 63 (0x3F)");
ATMEGA32U4_STATIC_ASSERT(ATMEGA32U4_HID_REPORT_MAX <= ATMEGA32U4_HID_EP_SIZE,
                         "ATmega32U4: boot report must fit into interrupt IN packet");
ATMEGA32U4_STATIC_ASSERT(ATMEGA32U4_EP0_SIZE == 8u || ATMEGA32U4_EP0_SIZE == 16u ||
                             ATMEGA32U4_EP0_SIZE == 32u || ATMEGA32U4_EP0_SIZE == 64u,
                         "ATmega32U4: bMaxPacketSize0 must be 8/16/32/64");

/* =========================================================================
 * Таблица дескрипторов, нейтральная к стеку.
 *
 * Стек/прошивка отдаёт дескрипторы через GET_DESCRIPTOR:
 *   DEVICE (0x01)     -> device / device_len
 *   CONFIGURATION(0x02)-> configuration / configuration_len
 *   STRING (0x03)      -> строки по индексам 0..3
 *   HID (0x21)         -> HID descriptor внутри configuration (смещение 18)
 *   REPORT (0x22)      -> report / report_len
 * ========================================================================= */
typedef struct {
    const uint8_t *device;
    uint8_t device_len;
    const uint8_t *configuration;
    uint16_t configuration_len;
    const uint8_t *report;
    uint16_t report_len;
    const uint8_t *string_lang;
    uint8_t string_lang_len;
    const uint8_t *string_manufacturer;
    uint8_t string_manufacturer_len;
    const uint8_t *string_product;
    uint8_t string_product_len;
    const uint8_t *string_serial;
    uint8_t string_serial_len;
} usb_descriptor_set_t;

static const usb_descriptor_set_t atmega32u4_hid_keyboard_descriptors
    ATMEGA32U4_DESC_UNUSED = {
    atmega32u4_hid_device_desc, (uint8_t)sizeof(atmega32u4_hid_device_desc),
    atmega32u4_hid_config_desc, (uint16_t)sizeof(atmega32u4_hid_config_desc),
    atmega32u4_hid_report_desc, (uint16_t)sizeof(atmega32u4_hid_report_desc),
    atmega32u4_hid_string_lang_desc,
    (uint8_t)sizeof(atmega32u4_hid_string_lang_desc),
    atmega32u4_hid_string_manufacturer_desc,
    (uint8_t)sizeof(atmega32u4_hid_string_manufacturer_desc),
    atmega32u4_hid_string_product_desc,
    (uint8_t)sizeof(atmega32u4_hid_string_product_desc),
    atmega32u4_hid_string_serial_desc,
    (uint8_t)sizeof(atmega32u4_hid_string_serial_desc)
};

#endif /* ATMEGA32U4_DESCRIPTORS_H */
