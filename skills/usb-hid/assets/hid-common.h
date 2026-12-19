/*
 * hid-common.h — именованные константы USB HID для прошивок и host-утилит.
 *
 * Скопируйте файл в проект и подключайте как:
 *     #include "hid-common.h"
 *
 * Источники: USB 2.0/3.x, §9 (дескрипторы и стандартные запросы);
 * USB HID 1.11/1.12, §6 (HID/Report descriptors), §7.2 (class requests),
 * Appendix B (boot protocol); USB HID Usage Tables.
 *
 * Правило: не использовать «магические» числа — брать константы отсюда.
 */
#ifndef USB_HID_COMMON_H
#define USB_HID_COMMON_H

#include <stdint.h>

/* =========================================================================
 * Типы дескрипторов USB (bDescriptorType)
 * ========================================================================= */
#define USB_DESC_TYPE_DEVICE                    0x01u
#define USB_DESC_TYPE_CONFIGURATION             0x02u
#define USB_DESC_TYPE_STRING                    0x03u
#define USB_DESC_TYPE_INTERFACE                 0x04u
#define USB_DESC_TYPE_ENDPOINT                  0x05u
#define USB_DESC_TYPE_DEVICE_QUALIFIER          0x06u
#define USB_DESC_TYPE_OTHER_SPEED_CONFIG        0x07u
#define USB_DESC_TYPE_INTERFACE_POWER           0x08u

/* Класс-специфичные дескрипторы HID */
#define USB_DESC_TYPE_HID                       0x21u  /* HID descriptor */
#define USB_DESC_TYPE_HID_REPORT                0x22u  /* Report descriptor */
#define USB_DESC_TYPE_HID_PHYSICAL              0x23u  /* Physical descriptor */

/* Стандартные длины дескрипторов (удобно для bLength) */
#define USB_DEVICE_DESC_LEN                     18u
#define USB_CONFIGURATION_DESC_LEN              9u
#define USB_INTERFACE_DESC_LEN                  9u
#define USB_ENDPOINT_DESC_LEN                   7u
#define USB_HID_DESC_LEN                        9u

/* =========================================================================
 * Класс HID: bInterfaceClass / bInterfaceSubClass / bInterfaceProtocol
 * ========================================================================= */
#define USB_CLASS_HID                           0x03u

/* bDeviceClass = 0: класс задаётся на уровне интерфейса */
#define USB_DEVICE_CLASS_PER_INTERFACE          0x00u
#define USB_DEVICE_SUBCLASS_NONE                0x00u
#define USB_DEVICE_PROTOCOL_NONE                0x00u

#define USB_HID_SUBCLASS_NONE                   0x00u  /* non-boot */
#define USB_HID_SUBCLASS_BOOT                   0x01u  /* boot-совместимый */

/* bInterfaceProtocol для boot-интерфейса (и 0 для non-boot) */
#define USB_HID_IFACE_PROTOCOL_NONE             0x00u
#define USB_HID_IFACE_PROTOCOL_KEYBOARD         0x01u
#define USB_HID_IFACE_PROTOCOL_MOUSE            0x02u

/* Текущий режим протокола в SET_PROTOCOL / GET_PROTOCOL */
#define HID_PROTOCOL_BOOT                       0x00u
#define HID_PROTOCOL_REPORT                     0x01u

/* Версия HID-спецификации в bcdHID (little-endian: 0x0111 -> 11 01) */
#define USB_HID_BCD_VERSION_1_00                0x0100u
#define USB_HID_BCD_VERSION_1_10                0x0110u
#define USB_HID_BCD_VERSION_1_11                0x0111u

/* Тип коллекции в HID-дескрипторе: обычно только Report */
#define USB_HID_NUM_DESCRIPTORS_REPORT_ONLY     1u

/* =========================================================================
 * bmRequestType: направление, тип запроса, получатель
 * ========================================================================= */
#define USB_BM_REQUEST_DIR_OUT                  0x00u
#define USB_BM_REQUEST_DIR_IN                   0x80u

#define USB_BM_REQUEST_TYPE_STANDARD            0x00u
#define USB_BM_REQUEST_TYPE_CLASS               0x20u
#define USB_BM_REQUEST_TYPE_VENDOR              0x40u

#define USB_BM_REQUEST_RECIP_DEVICE             0x00u
#define USB_BM_REQUEST_RECIP_INTERFACE          0x01u
#define USB_BM_REQUEST_RECIP_ENDPOINT           0x02u

/* Стандартный GET_DESCRIPTOR к устройству / интерфейсу */
#define USB_BM_REQUEST_TYPE_STANDARD_DEVICE_IN  \
    (USB_BM_REQUEST_DIR_IN | USB_BM_REQUEST_TYPE_STANDARD | USB_BM_REQUEST_RECIP_DEVICE)
#define USB_BM_REQUEST_TYPE_STANDARD_INTERFACE_IN \
    (USB_BM_REQUEST_DIR_IN | USB_BM_REQUEST_TYPE_STANDARD | USB_BM_REQUEST_RECIP_INTERFACE)

/* HID class requests адресуются интерфейсу: 0xA1 (IN) и 0x21 (OUT) */
#define HID_BM_REQUEST_TYPE_IN                  \
    (USB_BM_REQUEST_DIR_IN | USB_BM_REQUEST_TYPE_CLASS | USB_BM_REQUEST_RECIP_INTERFACE)
#define HID_BM_REQUEST_TYPE_OUT                 \
    (USB_BM_REQUEST_DIR_OUT | USB_BM_REQUEST_TYPE_CLASS | USB_BM_REQUEST_RECIP_INTERFACE)

/* Стандартные bRequest, используемые при работе с HID */
#define USB_REQ_GET_DESCRIPTOR                  0x06u
#define USB_REQ_SET_CONFIGURATION               0x09u

/* =========================================================================
 * HID class requests (bRequest)
 * ========================================================================= */
#define HID_REQ_GET_REPORT                      0x01u
#define HID_REQ_GET_IDLE                        0x02u
#define HID_REQ_GET_PROTOCOL                    0x03u
#define HID_REQ_SET_REPORT                      0x09u
#define HID_REQ_SET_IDLE                        0x0Au
#define HID_REQ_SET_PROTOCOL                    0x0Bu

/* =========================================================================
 * Report Type (старший байт wValue в GET_REPORT / SET_REPORT)
 * ========================================================================= */
#define HID_REPORT_TYPE_INPUT                   0x01u
#define HID_REPORT_TYPE_OUTPUT                  0x02u
#define HID_REPORT_TYPE_FEATURE                 0x03u

/* wValue = (ReportType << 8) | ReportID; ReportID = 0, если ID не используется */
#define HID_WVALUE_REPORT(report_type, report_id) \
    ((uint16_t)((((uint16_t)(report_type)) << 8) | ((uint16_t)(report_id))))

/* wValue = (DescriptorType << 8) | DescriptorIndex (для GET_DESCRIPTOR) */
#define USB_WVALUE_DESCRIPTOR(desc_type, desc_index) \
    ((uint16_t)((((uint16_t)(desc_type)) << 8) | ((uint16_t)(desc_index))))

/* Частые wValue для GET_DESCRIPTOR: HID 0x2100, Report 0x2200 */
#define USB_WVALUE_HID_DESCRIPTOR               USB_WVALUE_DESCRIPTOR(USB_DESC_TYPE_HID, 0u)
#define USB_WVALUE_HID_REPORT                   USB_WVALUE_DESCRIPTOR(USB_DESC_TYPE_HID_REPORT, 0u)

/* wValue для SET_IDLE: (Duration << 8) | ReportID */
#define HID_WVALUE_IDLE(duration, report_id) \
    ((uint16_t)((((uint16_t)(duration)) << 8) | ((uint16_t)(report_id))))

/* =========================================================================
 * Endpoint: bEndpointAddress, bmAttributes
 * ========================================================================= */
#define USB_EP_DIR_OUT                          0x00u
#define USB_EP_DIR_IN                           0x80u
#define USB_EP_NUM_MASK                         0x0Fu

#define USB_EP_ATTR_CONTROL                     0x00u
#define USB_EP_ATTR_ISOCHRONOUS                 0x01u
#define USB_EP_ATTR_BULK                        0x02u
#define USB_EP_ATTR_INTERRUPT                   0x03u

/* Интервал опроса interrupt endpoint для Full Speed, мс */
#define USB_HID_FS_INTERVAL_MS_10               0x0Au

/* =========================================================================
 * Configuration descriptor: bmAttributes, bMaxPower, bMaxPacketSize0
 * ========================================================================= */
#define USB_CONFIG_ATTR_RESERVED_BIT            0x80u  /* бит 7 всегда 1 */
#define USB_CONFIG_ATTR_SELF_POWERED            0x40u  /* бит 6 */
#define USB_CONFIG_ATTR_REMOTE_WAKEUP           0x20u  /* бит 5 */
#define USB_CONFIG_ATTR_BUS_POWERED             USB_CONFIG_ATTR_RESERVED_BIT
#define USB_CONFIG_ATTR_BUS_POWERED_WAKEUP      \
    (USB_CONFIG_ATTR_RESERVED_BIT | USB_CONFIG_ATTR_REMOTE_WAKEUP)
#define USB_CONFIG_ATTR_SELF_POWERED_NOWAKEUP   \
    (USB_CONFIG_ATTR_RESERVED_BIT | USB_CONFIG_ATTR_SELF_POWERED)
#define USB_CONFIG_ATTR_SELF_POWERED_WAKEUP     \
    (USB_CONFIG_ATTR_RESERVED_BIT | USB_CONFIG_ATTR_SELF_POWERED | USB_CONFIG_ATTR_REMOTE_WAKEUP)

/* bMaxPower в единицах 2 мА: 0x32 = 50 * 2 = 100 мА */
#define USB_CONFIG_MAX_POWER_UNIT_MA            2u
#define USB_CONFIG_BMAXPOWER_100MA              0x32u

/* Допустимый bMaxPacketSize0 для FS (должен быть <= FIFO EP0) */
#define USB_EP0_MAX_PACKET_SIZE_32              0x20u

/* LANGID (String descriptor index 0) */
#define USB_LANGID_ENGLISH_US                   0x0409u
#define USB_LANGID_RUSSIAN                      0x0419u

/* =========================================================================
 * Вспомогательные макросы для little-endian полей и строк
 * ========================================================================= */
#define USB_BYTE_MASK                           0xFFu
#define USB_BYTE_SHIFT                          8u

/* Младший/старший байт 16-битного поля в little-endian */
#define USB_U16_LO(value)                       ((uint8_t)((uint16_t)(value) & USB_BYTE_MASK))
#define USB_U16_HI(value)                       \
    ((uint8_t)(((uint16_t)(value) >> USB_BYTE_SHIFT) & USB_BYTE_MASK))

/* ASCII-символ в UTF-16LE: младший байт — код, старший — 0x00 */
#define USB_UTF16LE_ASCII(ch)                   ((uint8_t)(ch)), ((uint8_t)0x00u)
/* Длина строкового дескриптора: bLength(1) + bDescriptorType(1) + 2*N */
#define USB_STRING_DESC_LEN(chars)              ((uint8_t)(2u + ((chars) * 2u)))

/* Стандартные значения полей дескрипторов */
#define USB_BCD_USB_2_0                         0x0200u
#define USB_BCD_DEVICE_1_00                     0x0100u

#define USB_CONFIG_VALUE_1                      0x01u
#define USB_CONFIG_NUM_CONFIGURATIONS_1         0x01u
#define USB_CONFIG_NUM_INTERFACES_1             0x01u
#define USB_CONFIG_NUM_ENDPOINTS_1              0x01u
#define USB_CONFIG_NUM_ENDPOINTS_2              0x02u

#define USB_INTERFACE_NUMBER_0                  0x00u
#define USB_INTERFACE_ALTERNATE_0               0x00u
#define USB_STRING_INDEX_NONE                   0x00u
#define USB_STRING_INDEX_LANG                   0x00u
#define USB_STRING_INDEX_MANUFACTURER           0x01u
#define USB_STRING_INDEX_PRODUCT                0x02u
#define USB_STRING_INDEX_SERIAL                 0x03u

#define USB_HID_COUNTRY_CODE_NONE               0x00u
#define USB_HID_NUM_DESCRIPTORS_1               0x01u

#define USB_EP_NUM_1                            1u
#define USB_HID_EP_MAX_PACKET_SIZE_8            0x0008u

/* =========================================================================
 * HID Report Descriptor: префиксы item'ов (короткие item'ы, size=1)
 * ========================================================================= */
#define HID_ITEM_LONG                           0xFEu

/* Main items */
#define HID_ITEM_INPUT                          0x81u
#define HID_ITEM_OUTPUT                         0x91u
#define HID_ITEM_FEATURE                        0xB1u
#define HID_ITEM_COLLECTION                     0xA1u
#define HID_ITEM_END_COLLECTION                 0xC0u

/* Global items */
#define HID_ITEM_USAGE_PAGE                     0x05u  /* 1 байт данных */
#define HID_ITEM_USAGE_PAGE_2B                  0x06u  /* 2 байта данных, напр. 0xFF00 */
#define HID_ITEM_LOGICAL_MIN                    0x15u  /* 1 байт данных */
#define HID_ITEM_LOGICAL_MAX_1B                 0x25u  /* 1 байт данных */
#define HID_ITEM_LOGICAL_MAX_2B                 0x26u  /* 2 байта данных */
#define HID_ITEM_REPORT_SIZE                    0x75u
#define HID_ITEM_REPORT_ID                      0x85u
#define HID_ITEM_REPORT_COUNT                   0x95u

/* Local items */
#define HID_ITEM_USAGE                          0x09u
#define HID_ITEM_USAGE_MIN                      0x19u
#define HID_ITEM_USAGE_MAX                      0x29u

/* Типы коллекций */
#define HID_COLLECTION_PHYSICAL                 0x00u
#define HID_COLLECTION_APPLICATION              0x01u

/* Флаги Input/Output/Feature (Data/Var/Rel и Constant/Array) */
#define HID_MAIN_FLAG_DATA_ARRAY_ABS            0x00u
#define HID_MAIN_FLAG_CONST_ARRAY_ABS           0x01u
#define HID_MAIN_FLAG_DATA_VAR_ABS              0x02u
#define HID_MAIN_FLAG_CONST_VAR_ABS             0x03u
#define HID_MAIN_FLAG_DATA_VAR_REL              0x06u

/* =========================================================================
 * Usage Page и частые Usage ID (USB HID Usage Tables)
 * ========================================================================= */
#define HID_USAGE_PAGE_GENERIC_DESKTOP          0x01u
#define HID_USAGE_PAGE_KEYBOARD_KEYPAD          0x07u
#define HID_USAGE_PAGE_LED                      0x08u
#define HID_USAGE_PAGE_BUTTON                   0x09u
#define HID_USAGE_PAGE_CONSUMER                 0x0Cu
#define HID_USAGE_PAGE_VENDOR_DEFINED           0xFF00u

/* Generic Desktop */
#define HID_USAGE_POINTER                       0x01u
#define HID_USAGE_MOUSE                         0x02u
#define HID_USAGE_KEYBOARD                      0x06u
#define HID_USAGE_X                             0x30u
#define HID_USAGE_Y                             0x31u
#define HID_USAGE_WHEEL                         0x38u

/* Keyboard/Keypad */
#define HID_USAGE_KEY_LEFT_CONTROL              0xE0u
#define HID_USAGE_KEY_RIGHT_GUI                 0xE7u
#define HID_USAGE_KEY_MAX_BOOT                  0x65u /* 101 */

/* LED */
#define HID_USAGE_LED_NUM_LOCK                  0x01u
#define HID_USAGE_LED_KANA                      0x05u

/* Button */
#define HID_USAGE_BUTTON_1                      0x01u

/* Vendor-defined usages (Usage Page 0xFF00) */
#define HID_USAGE_VENDOR_1                      0x01u
#define HID_USAGE_VENDOR_2                      0x02u
#define HID_USAGE_VENDOR_3                      0x03u

/* =========================================================================
 * Частые значения Report Size/Count и Report ID для примеров
 * ========================================================================= */
#define HID_REPORT_SIZE_1                       1u
#define HID_REPORT_SIZE_3                       3u
#define HID_REPORT_SIZE_5                       5u
#define HID_REPORT_SIZE_8                       8u

#define HID_REPORT_COUNT_1                      1u
#define HID_REPORT_COUNT_2                      2u
#define HID_REPORT_COUNT_3                      3u
#define HID_REPORT_COUNT_4                      4u
#define HID_REPORT_COUNT_5                      5u
#define HID_REPORT_COUNT_6                      6u
#define HID_REPORT_COUNT_8                      8u

/* Report ID 1 — Input (8 байт данных), ID 2 — Output, ID 3 — Feature */
#define HID_REPORT_ID_INPUT                     1u
#define HID_REPORT_ID_OUTPUT                    2u
#define HID_REPORT_ID_FEATURE                   3u

/* Логические диапазоны, используемые в примерах */
#define HID_LOGICAL_MIN_ZERO                    0u
#define HID_LOGICAL_MAX_ONE                     1u
#define HID_LOGICAL_MIN_SIGNED_127              (-127)
#define HID_LOGICAL_MAX_SIGNED_127              127
#define HID_LOGICAL_MAX_BYTE                    0xFFu
#define HID_LOGICAL_MAX_KEYBOARD_BOOT           0x65u

#endif /* USB_HID_COMMON_H */
