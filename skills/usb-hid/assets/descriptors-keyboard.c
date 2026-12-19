/*
 * descriptors-keyboard.c — шаблон дескрипторов USB HID клавиатуры.
 *
 * Устройство: boot-совместимая клавиатура (bInterfaceSubClass=1,
 * bInterfaceProtocol=1), 8-байтный input-отчёт (modifiers, reserved,
 * 6 keycodes) и 1-байтный output-отчёт (5 LED + 3 padding).
 *
 * Скопируйте файл в проект, подключите hid-common.h и разместите массивы
 * в подходящей секции памяти MCU (для C51 — code, для ARM — rodata).
 *
 * Соответствие hex-примеру: report descriptor совпадает с
 * report-descriptor-keyboard.hex (63 байта, 0x3F).
 */
#include <stdint.h>
#include "hid-common.h"

/* =========================================================================
 * Device descriptor: VID 0x1234, PID 0x0001, bMaxPacketSize0 = 32
 * ========================================================================= */
static const uint8_t usb_hid_keyboard_device_desc[] = {
    USB_DEVICE_DESC_LEN,                       /* 0x12: bLength = 18 */
    USB_DESC_TYPE_DEVICE,                      /* 0x01: DEVICE */
    USB_U16_LO(USB_BCD_USB_2_0),               /* bcdUSB LSB = 0x00 */
    USB_U16_HI(USB_BCD_USB_2_0),               /* bcdUSB MSB = 0x02 (USB 2.0) */
    USB_DEVICE_CLASS_PER_INTERFACE,            /* bDeviceClass = 0 (класс на интерфейсе) */
    USB_DEVICE_SUBCLASS_NONE,                  /* bDeviceSubClass = 0 */
    USB_DEVICE_PROTOCOL_NONE,                  /* bDeviceProtocol = 0 */
    USB_EP0_MAX_PACKET_SIZE_32,                /* bMaxPacketSize0 = 32 (<= FIFO EP0) */
    USB_U16_LO(0x1234u),                       /* idVendor LSB = 0x34 */
    USB_U16_HI(0x1234u),                       /* idVendor MSB = 0x12 */
    USB_U16_LO(0x0001u),                       /* idProduct LSB = 0x01 */
    USB_U16_HI(0x0001u),                       /* idProduct MSB = 0x00 */
    USB_U16_LO(USB_BCD_DEVICE_1_00),           /* bcdDevice LSB = 0x00 */
    USB_U16_HI(USB_BCD_DEVICE_1_00),           /* bcdDevice MSB = 0x01 */
    USB_STRING_INDEX_MANUFACTURER,             /* iManufacturer = 1 "ACME" */
    USB_STRING_INDEX_PRODUCT,                  /* iProduct = 2 "HID Keyboard" */
    USB_STRING_INDEX_SERIAL,                   /* iSerialNumber = 3 "0001" */
    USB_CONFIG_NUM_CONFIGURATIONS_1            /* bNumConfigurations = 1 */
};

/* =========================================================================
 * Report descriptor: boot-совместимая клавиатура, 63 байта (0x3F).
 * Input:  8 байт (modifiers[8], reserved, keycodes[6])
 * Output: 1 байт (LED[5], padding[3])
 * ========================================================================= */
static const uint8_t usb_hid_keyboard_report_desc[] = {
    HID_ITEM_USAGE_PAGE, HID_USAGE_PAGE_GENERIC_DESKTOP,      /* 05 01: Usage Page (Generic Desktop) */
    HID_ITEM_USAGE, HID_USAGE_KEYBOARD,                        /* 09 06: Usage (Keyboard) */
    HID_ITEM_COLLECTION, HID_COLLECTION_APPLICATION,           /* A1 01: Collection (Application) */

    HID_ITEM_USAGE_PAGE, HID_USAGE_PAGE_KEYBOARD_KEYPAD,       /* 05 07: Usage Page (Keyboard/Keypad) */
    HID_ITEM_USAGE_MIN, HID_USAGE_KEY_LEFT_CONTROL,            /* 19 E0: Usage Minimum (Left Control) */
    HID_ITEM_USAGE_MAX, HID_USAGE_KEY_RIGHT_GUI,               /* 29 E7: Usage Maximum (Right GUI) */
    HID_ITEM_LOGICAL_MIN, HID_LOGICAL_MIN_ZERO,                /* 15 00: Logical Minimum (0) */
    HID_ITEM_LOGICAL_MAX_1B, HID_LOGICAL_MAX_ONE,              /* 25 01: Logical Maximum (1) */
    HID_ITEM_REPORT_SIZE, HID_REPORT_SIZE_1,                   /* 75 01: Report Size (1 бит) */
    HID_ITEM_REPORT_COUNT, HID_REPORT_COUNT_8,                 /* 95 08: Report Count (8) */
    HID_ITEM_INPUT, HID_MAIN_FLAG_DATA_VAR_ABS,                /* 81 02: Input (Data, Var, Abs) — 8 модификаторов */

    HID_ITEM_REPORT_COUNT, HID_REPORT_COUNT_1,                 /* 95 01: Report Count (1) */
    HID_ITEM_REPORT_SIZE, HID_REPORT_SIZE_8,                   /* 75 08: Report Size (8 бит) */
    HID_ITEM_INPUT, HID_MAIN_FLAG_CONST_ARRAY_ABS,             /* 81 01: Input (Constant, Array, Abs) — reserved byte */

    /* LED output report: 5 бит LED + 3 бита padding = 1 байт */
    HID_ITEM_USAGE_PAGE, HID_USAGE_PAGE_LED,                   /* 05 08: Usage Page (LED) */
    HID_ITEM_USAGE_MIN, HID_USAGE_LED_NUM_LOCK,                /* 19 01: Usage Minimum (Num Lock) */
    HID_ITEM_USAGE_MAX, HID_USAGE_LED_KANA,                    /* 29 05: Usage Maximum (Kana) */
    HID_ITEM_REPORT_COUNT, HID_REPORT_COUNT_5,                 /* 95 05: Report Count (5) */
    HID_ITEM_REPORT_SIZE, HID_REPORT_SIZE_1,                   /* 75 01: Report Size (1 бит) */
    HID_ITEM_OUTPUT, HID_MAIN_FLAG_DATA_VAR_ABS,               /* 91 02: Output (Data, Var, Abs) — 5 LED */
    HID_ITEM_REPORT_COUNT, HID_REPORT_COUNT_1,                 /* 95 01: Report Count (1) */
    HID_ITEM_REPORT_SIZE, HID_REPORT_SIZE_3,                   /* 75 03: Report Size (3 бита) */
    HID_ITEM_OUTPUT, HID_MAIN_FLAG_CONST_ARRAY_ABS,            /* 91 01: Output (Constant, Array, Abs) — padding */

    /* 6 keycodes: массив Usage ID 0..101 */
    HID_ITEM_REPORT_COUNT, HID_REPORT_COUNT_6,                 /* 95 06: Report Count (6) */
    HID_ITEM_REPORT_SIZE, HID_REPORT_SIZE_8,                   /* 75 08: Report Size (8 бит) */
    HID_ITEM_LOGICAL_MIN, HID_LOGICAL_MIN_ZERO,                /* 15 00: Logical Minimum (0) */
    HID_ITEM_LOGICAL_MAX_1B, HID_LOGICAL_MAX_KEYBOARD_BOOT,    /* 25 65: Logical Maximum (101) */
    HID_ITEM_USAGE_PAGE, HID_USAGE_PAGE_KEYBOARD_KEYPAD,       /* 05 07: Usage Page (Keyboard/Keypad) */
    HID_ITEM_USAGE_MIN, 0x00u,                                 /* 19 00: Usage Minimum (0) */
    HID_ITEM_USAGE_MAX, HID_USAGE_KEY_MAX_BOOT,                /* 29 65: Usage Maximum (101) */
    HID_ITEM_INPUT, HID_MAIN_FLAG_DATA_ARRAY_ABS,              /* 81 00: Input (Data, Array, Abs) — 6 keycodes */

    HID_ITEM_END_COLLECTION                                   /* C0: End Collection */
};

/* Полная длина configuration descriptor: config + interface + HID + endpoint. */
#define KEYBOARD_CONFIG_TOTAL_LEN \
    (USB_CONFIGURATION_DESC_LEN + USB_INTERFACE_DESC_LEN + \
     USB_HID_DESC_LEN + USB_ENDPOINT_DESC_LEN)

/* =========================================================================
 * Configuration descriptor (34 байта = 0x22): 1 интерфейс, HID 1.11,
 * 1 interrupt IN endpoint, bus-powered 100 мА.
 * ========================================================================= */
static const uint8_t usb_hid_keyboard_config_desc[] = {
    /* Configuration descriptor */
    USB_CONFIGURATION_DESC_LEN,                /* 09: bLength = 9 */
    USB_DESC_TYPE_CONFIGURATION,               /* 02: CONFIGURATION */
    USB_U16_LO(KEYBOARD_CONFIG_TOTAL_LEN),     /* 22: wTotalLength LSB = 34 */
    USB_U16_HI(KEYBOARD_CONFIG_TOTAL_LEN),     /* 00: wTotalLength MSB = 0 */
    USB_CONFIG_NUM_INTERFACES_1,               /* 01: bNumInterfaces = 1 */
    USB_CONFIG_VALUE_1,                        /* 01: bConfigurationValue = 1 */
    USB_STRING_INDEX_NONE,                     /* 00: iConfiguration = 0 */
    USB_CONFIG_ATTR_BUS_POWERED,               /* 80: bmAttributes (bit7=1, bus-powered) */
    USB_CONFIG_BMAXPOWER_100MA,                /* 32: bMaxPower = 100 мА (0x32 * 2) */

    /* Interface descriptor: boot-клавиатура */
    USB_INTERFACE_DESC_LEN,                    /* 09: bLength = 9 */
    USB_DESC_TYPE_INTERFACE,                   /* 04: INTERFACE */
    USB_INTERFACE_NUMBER_0,                    /* 00: bInterfaceNumber = 0 */
    USB_INTERFACE_ALTERNATE_0,                 /* 00: bAlternateSetting = 0 */
    USB_CONFIG_NUM_ENDPOINTS_1,                /* 01: bNumEndpoints = 1 (IN) */
    USB_CLASS_HID,                             /* 03: bInterfaceClass = HID */
    USB_HID_SUBCLASS_BOOT,                     /* 01: bInterfaceSubClass = Boot */
    USB_HID_IFACE_PROTOCOL_KEYBOARD,           /* 01: bInterfaceProtocol = Keyboard */
    USB_STRING_INDEX_NONE,                     /* 00: iInterface = 0 */

    /* HID descriptor (0x21): Report descriptor длиной sizeof(...) = 63 */
    USB_HID_DESC_LEN,                          /* 09: bLength = 9 */
    USB_DESC_TYPE_HID,                         /* 21: HID */
    USB_U16_LO(USB_HID_BCD_VERSION_1_11),      /* 11: bcdHID LSB = 0x11 */
    USB_U16_HI(USB_HID_BCD_VERSION_1_11),      /* 01: bcdHID MSB = 0x01 (HID 1.11) */
    USB_HID_COUNTRY_CODE_NONE,                 /* 00: bCountryCode = 0 */
    USB_HID_NUM_DESCRIPTORS_1,                 /* 01: bNumDescriptors = 1 */
    USB_DESC_TYPE_HID_REPORT,                  /* 22: bDescriptorType = Report */
    USB_U16_LO(sizeof(usb_hid_keyboard_report_desc)), /* 3F: wDescriptorLength LSB = 63 */
    USB_U16_HI(sizeof(usb_hid_keyboard_report_desc)), /* 00: wDescriptorLength MSB = 0 */

    /* Endpoint descriptor: interrupt IN, 8 байт, интервал 10 мс */
    USB_ENDPOINT_DESC_LEN,                     /* 07: bLength = 7 */
    USB_DESC_TYPE_ENDPOINT,                    /* 05: ENDPOINT */
    (uint8_t)(USB_EP_DIR_IN | USB_EP_NUM_1),   /* 81: EP1 IN */
    USB_EP_ATTR_INTERRUPT,                     /* 03: Interrupt */
    USB_U16_LO(USB_HID_EP_MAX_PACKET_SIZE_8),  /* 08: wMaxPacketSize LSB = 8 */
    USB_U16_HI(USB_HID_EP_MAX_PACKET_SIZE_8),  /* 00: wMaxPacketSize MSB = 0 */
    USB_HID_FS_INTERVAL_MS_10                  /* 0A: bInterval = 10 мс */
};

/* =========================================================================
 * String descriptors (индексы: 0 — язык, 1 — производитель, 2 — продукт,
 * 3 — серийный номер). Все строки в UTF-16LE.
 * ========================================================================= */
static const uint8_t usb_hid_keyboard_string_lang_desc[] = {
    0x04u,                                     /* bLength = 4 */
    USB_DESC_TYPE_STRING,                      /* 03: STRING */
    USB_U16_LO(USB_LANGID_ENGLISH_US),         /* 09: LANGID LSB = 0x09 */
    USB_U16_HI(USB_LANGID_ENGLISH_US)          /* 04: LANGID MSB = 0x04 (0x0409) */
};

static const uint8_t usb_hid_keyboard_string_manufacturer_desc[] = {
    USB_STRING_DESC_LEN(4),                    /* 0A: bLength = 2 + 4*2 */
    USB_DESC_TYPE_STRING,                      /* 03: STRING */
    0x41u, 0x00u,                              /* 'A' */
    0x43u, 0x00u,                              /* 'C' */
    0x4Du, 0x00u,                              /* 'M' */
    0x45u, 0x00u                               /* 'E' */
};

static const uint8_t usb_hid_keyboard_string_product_desc[] = {
    USB_STRING_DESC_LEN(12),                   /* 1A: bLength = 2 + 12*2 */
    USB_DESC_TYPE_STRING,                      /* 03: STRING */
    0x48u, 0x00u, 0x49u, 0x00u, 0x44u, 0x00u,  /* "HID" */
    0x20u, 0x00u,                              /* ' ' */
    0x4Bu, 0x00u, 0x65u, 0x00u, 0x79u, 0x00u,  /* "Key" */
    0x62u, 0x00u, 0x6Fu, 0x00u, 0x61u, 0x00u,  /* "boa" */
    0x72u, 0x00u, 0x64u, 0x00u                 /* "rd" */
};

static const uint8_t usb_hid_keyboard_string_serial_desc[] = {
    USB_STRING_DESC_LEN(4),                    /* 0A: bLength = 2 + 4*2 */
    USB_DESC_TYPE_STRING,                      /* 03: STRING */
    0x30u, 0x00u, 0x30u, 0x00u,                /* "00" */
    0x30u, 0x00u, 0x31u, 0x00u                 /* "01" */
};

/* Проверка согласованности длин на этапе компиляции (C11). */
_Static_assert(sizeof(usb_hid_keyboard_device_desc) == USB_DEVICE_DESC_LEN,
               "device descriptor length mismatch");
_Static_assert(sizeof(usb_hid_keyboard_config_desc) == KEYBOARD_CONFIG_TOTAL_LEN,
               "configuration descriptor wTotalLength mismatch");
_Static_assert(sizeof(usb_hid_keyboard_report_desc) == 63u,
               "report descriptor length changed: update docs/hex");

/* Ссылка на все массивы: не даёт компилятору ругаться на неиспользуемые
 * static const и служит удобной таблицей для прошивки. */
const struct {
    const uint8_t *device;
    uint8_t device_len;
    const uint8_t *configuration;
    uint8_t configuration_len;
    const uint8_t *report;
    uint8_t report_len;
    const uint8_t *string_lang;
    uint8_t string_lang_len;
    const uint8_t *string_manufacturer;
    uint8_t string_manufacturer_len;
    const uint8_t *string_product;
    uint8_t string_product_len;
    const uint8_t *string_serial;
    uint8_t string_serial_len;
} usb_hid_keyboard_descriptors = {
    usb_hid_keyboard_device_desc, (uint8_t)sizeof(usb_hid_keyboard_device_desc),
    usb_hid_keyboard_config_desc, (uint8_t)sizeof(usb_hid_keyboard_config_desc),
    usb_hid_keyboard_report_desc, (uint8_t)sizeof(usb_hid_keyboard_report_desc),
    usb_hid_keyboard_string_lang_desc, (uint8_t)sizeof(usb_hid_keyboard_string_lang_desc),
    usb_hid_keyboard_string_manufacturer_desc,
    (uint8_t)sizeof(usb_hid_keyboard_string_manufacturer_desc),
    usb_hid_keyboard_string_product_desc, (uint8_t)sizeof(usb_hid_keyboard_string_product_desc),
    usb_hid_keyboard_string_serial_desc, (uint8_t)sizeof(usb_hid_keyboard_string_serial_desc)
};
