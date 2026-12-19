/*
 * descriptors-mouse.c — шаблон дескрипторов USB HID мыши.
 *
 * Устройство: boot-совместимая мышь (bInterfaceSubClass=1,
 * bInterfaceProtocol=2), 4-байтный input-отчёт: buttons (3 бита) + padding (5),
 * X, Y, Wheel (по 8 бит, относительные).
 *
 * Скопируйте файл в проект, подключите hid-common.h и разместите массивы
 * в подходящей секции памяти MCU (для C51 — code, для ARM — rodata).
 */
#include <stdint.h>
#include "hid-common.h"

/* =========================================================================
 * Device descriptor: VID 0x1234, PID 0x0002, bMaxPacketSize0 = 32
 * ========================================================================= */
static const uint8_t usb_hid_mouse_device_desc[] = {
    USB_DEVICE_DESC_LEN,                       /* 0x12: bLength = 18 */
    USB_DESC_TYPE_DEVICE,                      /* 0x01: DEVICE */
    USB_U16_LO(USB_BCD_USB_2_0),               /* bcdUSB LSB = 0x00 */
    USB_U16_HI(USB_BCD_USB_2_0),               /* bcdUSB MSB = 0x02 (USB 2.0) */
    USB_DEVICE_CLASS_PER_INTERFACE,            /* bDeviceClass = 0 */
    USB_DEVICE_SUBCLASS_NONE,                  /* bDeviceSubClass = 0 */
    USB_DEVICE_PROTOCOL_NONE,                  /* bDeviceProtocol = 0 */
    USB_EP0_MAX_PACKET_SIZE_32,                /* bMaxPacketSize0 = 32 */
    USB_U16_LO(0x1234u),                       /* idVendor LSB = 0x34 */
    USB_U16_HI(0x1234u),                       /* idVendor MSB = 0x12 */
    USB_U16_LO(0x0002u),                       /* idProduct LSB = 0x02 */
    USB_U16_HI(0x0002u),                       /* idProduct MSB = 0x00 */
    USB_U16_LO(USB_BCD_DEVICE_1_00),           /* bcdDevice LSB = 0x00 */
    USB_U16_HI(USB_BCD_DEVICE_1_00),           /* bcdDevice MSB = 0x01 */
    USB_STRING_INDEX_MANUFACTURER,             /* iManufacturer = 1 "ACME" */
    USB_STRING_INDEX_PRODUCT,                  /* iProduct = 2 "HID Mouse" */
    USB_STRING_INDEX_SERIAL,                   /* iSerialNumber = 3 "0001" */
    USB_CONFIG_NUM_CONFIGURATIONS_1            /* bNumConfigurations = 1 */
};

/* =========================================================================
 * Report descriptor: мышь 3 кнопки + X/Y/Wheel, 52 байта (0x34).
 * Input: 1 байт buttons/padding + 3 байта X/Y/Wheel = 4 байта.
 * ========================================================================= */
static const uint8_t usb_hid_mouse_report_desc[] = {
    HID_ITEM_USAGE_PAGE, HID_USAGE_PAGE_GENERIC_DESKTOP,       /* 05 01: Usage Page (Generic Desktop) */
    HID_ITEM_USAGE, HID_USAGE_MOUSE,                            /* 09 02: Usage (Mouse) */
    HID_ITEM_COLLECTION, HID_COLLECTION_APPLICATION,            /* A1 01: Collection (Application) */
    HID_ITEM_USAGE, HID_USAGE_POINTER,                          /* 09 01: Usage (Pointer) */
    HID_ITEM_COLLECTION, HID_COLLECTION_PHYSICAL,               /* A1 00: Collection (Physical) */

    /* Кнопки: 3 бита Button 1..3 + 5 бит padding = 1 байт */
    HID_ITEM_USAGE_PAGE, HID_USAGE_PAGE_BUTTON,                 /* 05 09: Usage Page (Button) */
    HID_ITEM_USAGE_MIN, HID_USAGE_BUTTON_1,                     /* 19 01: Usage Minimum (Button 1) */
    HID_ITEM_USAGE_MAX, 0x03u,                                  /* 29 03: Usage Maximum (Button 3) */
    HID_ITEM_LOGICAL_MIN, HID_LOGICAL_MIN_ZERO,                 /* 15 00: Logical Minimum (0) */
    HID_ITEM_LOGICAL_MAX_1B, HID_LOGICAL_MAX_ONE,               /* 25 01: Logical Maximum (1) */
    HID_ITEM_REPORT_COUNT, HID_REPORT_COUNT_3,                  /* 95 03: Report Count (3) */
    HID_ITEM_REPORT_SIZE, HID_REPORT_SIZE_1,                    /* 75 01: Report Size (1 бит) */
    HID_ITEM_INPUT, HID_MAIN_FLAG_DATA_VAR_ABS,                 /* 81 02: Input (Data, Var, Abs) — 3 кнопки */
    HID_ITEM_REPORT_COUNT, HID_REPORT_COUNT_1,                  /* 95 01: Report Count (1) */
    HID_ITEM_REPORT_SIZE, HID_REPORT_SIZE_5,                    /* 75 05: Report Size (5 бит) */
    HID_ITEM_INPUT, HID_MAIN_FLAG_CONST_VAR_ABS,                /* 81 03: Input (Constant, Var, Abs) — padding */

    /* Оси: X, Y, Wheel — относительные, -127..127 */
    HID_ITEM_USAGE_PAGE, HID_USAGE_PAGE_GENERIC_DESKTOP,        /* 05 01: Usage Page (Generic Desktop) */
    HID_ITEM_USAGE, HID_USAGE_X,                                /* 09 30: Usage (X) */
    HID_ITEM_USAGE, HID_USAGE_Y,                                /* 09 31: Usage (Y) */
    HID_ITEM_USAGE, HID_USAGE_WHEEL,                            /* 09 38: Usage (Wheel) */
    HID_ITEM_LOGICAL_MIN, 0x81u,                                /* 15 81: Logical Minimum (-127) */
    HID_ITEM_LOGICAL_MAX_1B, 0x7Fu,                             /* 25 7F: Logical Maximum (+127) */
    HID_ITEM_REPORT_SIZE, HID_REPORT_SIZE_8,                    /* 75 08: Report Size (8 бит) */
    HID_ITEM_REPORT_COUNT, HID_REPORT_COUNT_3,                  /* 95 03: Report Count (3) */
    HID_ITEM_INPUT, HID_MAIN_FLAG_DATA_VAR_REL,                 /* 81 06: Input (Data, Var, Rel) — X/Y/Wheel */

    HID_ITEM_END_COLLECTION,                                    /* C0: End Collection (Physical) */
    HID_ITEM_END_COLLECTION                                     /* C0: End Collection (Application) */
};

/* Полная длина configuration descriptor: config + interface + HID + endpoint. */
#define MOUSE_CONFIG_TOTAL_LEN \
    (USB_CONFIGURATION_DESC_LEN + USB_INTERFACE_DESC_LEN + \
     USB_HID_DESC_LEN + USB_ENDPOINT_DESC_LEN)

/* =========================================================================
 * Configuration descriptor (34 байта = 0x22): 1 интерфейс, HID 1.11,
 * 1 interrupt IN endpoint, bus-powered 100 мА.
 * ========================================================================= */
static const uint8_t usb_hid_mouse_config_desc[] = {
    /* Configuration descriptor */
    USB_CONFIGURATION_DESC_LEN,                /* 09: bLength = 9 */
    USB_DESC_TYPE_CONFIGURATION,               /* 02: CONFIGURATION */
    USB_U16_LO(MOUSE_CONFIG_TOTAL_LEN),        /* 22: wTotalLength LSB = 34 */
    USB_U16_HI(MOUSE_CONFIG_TOTAL_LEN),        /* 00: wTotalLength MSB = 0 */
    USB_CONFIG_NUM_INTERFACES_1,               /* 01: bNumInterfaces = 1 */
    USB_CONFIG_VALUE_1,                        /* 01: bConfigurationValue = 1 */
    USB_STRING_INDEX_NONE,                     /* 00: iConfiguration = 0 */
    USB_CONFIG_ATTR_BUS_POWERED,               /* 80: bmAttributes (bus-powered) */
    USB_CONFIG_BMAXPOWER_100MA,                /* 32: bMaxPower = 100 мА */

    /* Interface descriptor: boot-мышь */
    USB_INTERFACE_DESC_LEN,                    /* 09: bLength = 9 */
    USB_DESC_TYPE_INTERFACE,                   /* 04: INTERFACE */
    USB_INTERFACE_NUMBER_0,                    /* 00: bInterfaceNumber = 0 */
    USB_INTERFACE_ALTERNATE_0,                 /* 00: bAlternateSetting = 0 */
    USB_CONFIG_NUM_ENDPOINTS_1,                /* 01: bNumEndpoints = 1 (IN) */
    USB_CLASS_HID,                             /* 03: bInterfaceClass = HID */
    USB_HID_SUBCLASS_BOOT,                     /* 01: bInterfaceSubClass = Boot */
    USB_HID_IFACE_PROTOCOL_MOUSE,              /* 02: bInterfaceProtocol = Mouse */
    USB_STRING_INDEX_NONE,                     /* 00: iInterface = 0 */

    /* HID descriptor (0x21): Report descriptor длиной sizeof(...) = 52 */
    USB_HID_DESC_LEN,                          /* 09: bLength = 9 */
    USB_DESC_TYPE_HID,                         /* 21: HID */
    USB_U16_LO(USB_HID_BCD_VERSION_1_11),      /* 11: bcdHID LSB */
    USB_U16_HI(USB_HID_BCD_VERSION_1_11),      /* 01: bcdHID MSB (HID 1.11) */
    USB_HID_COUNTRY_CODE_NONE,                 /* 00: bCountryCode = 0 */
    USB_HID_NUM_DESCRIPTORS_1,                 /* 01: bNumDescriptors = 1 */
    USB_DESC_TYPE_HID_REPORT,                  /* 22: bDescriptorType = Report */
    USB_U16_LO(sizeof(usb_hid_mouse_report_desc)), /* 34: wDescriptorLength LSB = 52 */
    USB_U16_HI(sizeof(usb_hid_mouse_report_desc)), /* 00: wDescriptorLength MSB = 0 */

    /* Endpoint descriptor: interrupt IN, 4 байта, интервал 10 мс */
    USB_ENDPOINT_DESC_LEN,                     /* 07: bLength = 7 */
    USB_DESC_TYPE_ENDPOINT,                    /* 05: ENDPOINT */
    (uint8_t)(USB_EP_DIR_IN | USB_EP_NUM_1),   /* 81: EP1 IN */
    USB_EP_ATTR_INTERRUPT,                     /* 03: Interrupt */
    0x04u,                                     /* 04: wMaxPacketSize LSB = 4 байта отчёта */
    0x00u,                                     /* 00: wMaxPacketSize MSB = 0 */
    USB_HID_FS_INTERVAL_MS_10                  /* 0A: bInterval = 10 мс */
};

/* =========================================================================
 * String descriptors (индексы: 0 — язык, 1 — производитель, 2 — продукт,
 * 3 — серийный номер). Все строки в UTF-16LE.
 * ========================================================================= */
static const uint8_t usb_hid_mouse_string_lang_desc[] = {
    0x04u,                                     /* bLength = 4 */
    USB_DESC_TYPE_STRING,                      /* 03: STRING */
    USB_U16_LO(USB_LANGID_ENGLISH_US),         /* 09: LANGID LSB = 0x09 */
    USB_U16_HI(USB_LANGID_ENGLISH_US)          /* 04: LANGID MSB = 0x04 (0x0409) */
};

static const uint8_t usb_hid_mouse_string_manufacturer_desc[] = {
    USB_STRING_DESC_LEN(4),                    /* 0A: bLength = 2 + 4*2 */
    USB_DESC_TYPE_STRING,                      /* 03: STRING */
    0x41u, 0x00u,                              /* 'A' */
    0x43u, 0x00u,                              /* 'C' */
    0x4Du, 0x00u,                              /* 'M' */
    0x45u, 0x00u                               /* 'E' */
};

static const uint8_t usb_hid_mouse_string_product_desc[] = {
    USB_STRING_DESC_LEN(9),                    /* 14: bLength = 2 + 9*2 */
    USB_DESC_TYPE_STRING,                      /* 03: STRING */
    0x48u, 0x00u, 0x49u, 0x00u, 0x44u, 0x00u,  /* "HID" */
    0x20u, 0x00u,                              /* ' ' */
    0x4Du, 0x00u, 0x6Fu, 0x00u, 0x75u, 0x00u,  /* "Mou" */
    0x73u, 0x00u, 0x65u, 0x00u                 /* "se" */
};

static const uint8_t usb_hid_mouse_string_serial_desc[] = {
    USB_STRING_DESC_LEN(4),                    /* 0A: bLength = 2 + 4*2 */
    USB_DESC_TYPE_STRING,                      /* 03: STRING */
    0x30u, 0x00u, 0x30u, 0x00u,                /* "00" */
    0x30u, 0x00u, 0x31u, 0x00u                 /* "01" */
};

/* Проверка согласованности длин на этапе компиляции (C11). */
_Static_assert(sizeof(usb_hid_mouse_device_desc) == USB_DEVICE_DESC_LEN,
               "device descriptor length mismatch");
_Static_assert(sizeof(usb_hid_mouse_config_desc) == MOUSE_CONFIG_TOTAL_LEN,
               "configuration descriptor wTotalLength mismatch");
_Static_assert(sizeof(usb_hid_mouse_report_desc) == 52u,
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
} usb_hid_mouse_descriptors = {
    usb_hid_mouse_device_desc, (uint8_t)sizeof(usb_hid_mouse_device_desc),
    usb_hid_mouse_config_desc, (uint8_t)sizeof(usb_hid_mouse_config_desc),
    usb_hid_mouse_report_desc, (uint8_t)sizeof(usb_hid_mouse_report_desc),
    usb_hid_mouse_string_lang_desc, (uint8_t)sizeof(usb_hid_mouse_string_lang_desc),
    usb_hid_mouse_string_manufacturer_desc,
    (uint8_t)sizeof(usb_hid_mouse_string_manufacturer_desc),
    usb_hid_mouse_string_product_desc, (uint8_t)sizeof(usb_hid_mouse_string_product_desc),
    usb_hid_mouse_string_serial_desc, (uint8_t)sizeof(usb_hid_mouse_string_serial_desc)
};
