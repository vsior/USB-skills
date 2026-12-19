/*
 * v-usb-usbconfig-nano.h — пример usbconfig.h для ATmega328PB (Arduino Nano v3.0)
 * с V-USB: HID low-speed (USB 1.1, 1.5 Мбит/с).
 *
 * Цель:
 *   - MCU: ATmega328PB, 16 МГц, внешний кварц, 5 В питание;
 *   - USB: программный V-USB, HID (boot-клавиатура — пример);
 *   - D+ на PD2/INT0 (Arduino D2), D− на PD4 (Arduino D4).
 *
 * Требования:
 *   - исходники usbdrv/ выбранной версии V-USB и собственный usbconfig.h
 *     (этот файл — пример, а не готовый проект);
 *   - имена макросов, callback'ов и значения USB_CFG_DESCR_PROPS_* зависят
 *     от версии V-USB — сверить с usbdrv.h/usbconfig.h выбранной версии;
 *   - аппаратная доработка: pull-up 1.5 кОм с D− на 3.3 В, стабилитроны 3.6 В
 *     на D+/D−, отключение USB-UART моста от линий V-USB или отдельный разъём,
 *     проверка CC pull-down 5.1 кОм у USB Type-C.
 *
 * ВНИМАНИЕ:
 *   - это НЕ полный проект: нет аппаратной доработки, сборки и прошивки;
 *   - запись fuse/erase/flash — только с явным подтверждением пользователя;
 *   - исходники V-USB в этот репозиторий не копировать; лицензию V-USB
 *     (GPLv2/коммерческая) проверить перед использованием.
 *
 * Источники: документация V-USB (Objective Development), datasheet ATmega328PB,
 * USB 2.0 (low-speed), USB HID 1.11/1.12, ../references/arduino-nano-v3.md.
 */
#ifndef V_USB_USBCONFIG_NANO_H
#define V_USB_USBCONFIG_NANO_H

/* =========================================================================
 * Пины V-USB
 *
 * D+ должен быть на выводе с внешним прерыванием INT0 — у ATmega328PB это
 * PD2 (Arduino D2). D− — на свободном выводе порта D, здесь PD4 (Arduino D4).
 * Если D+/D− разведены иначе, поменяйте биты и адаптируйте USB_INTR_* ниже
 * (для другого вывода D+ потребуется другой источник прерывания).
 * ========================================================================= */
#define USB_CFG_IOPORTNAME          D
#define USB_CFG_DMINUS_BIT          4       /* PD4 (Arduino D4) */
#define USB_CFG_DPLUS_BIT           2       /* PD2/INT0 (Arduino D2) */

/*
 * Управляемый pull-up (usbDeviceConnect()/usbDeviceDisconnect()) требует
 * свободного GPIO + транзистора; PD2/PD4 заняты D+/D−. Если не используете,
 * оставьте закомментированным — тогда pull-up постоянный (1.5 кОм с D− на 3.3 В).
 * ВНИМАНИЕ: не указывать здесь PD2/PD4; имена макросов сверить с версией V-USB.
 */
/* #define USB_CFG_PULLUP_IOPORTNAME   B */
/* #define USB_CFG_PULLUP_BIT          0 */

/* =========================================================================
 * Тактирование
 *
 * Внешний кварц 16 МГц; в сборке задать F_CPU=16000000UL.
 * V-USB чувствителен к точности частоты: керамический резонатор — риск,
 * внутренний RC 8 МГц не использовать.
 * ========================================================================= */
#define USB_CFG_CLOCK_KHZ           16000

/* =========================================================================
 * Идентификация устройства
 *
 * TODO: заменить VID/PID на собственный или разрешённый производителем.
 * Тестовые VID/PID V-USB нельзя использовать в продукте без ограничений.
 * ========================================================================= */
/* V-USB передаёт идентификаторы как байты USB-дескриптора (little-endian):
 * 0x16C0 = 0xC0, 0x16; 0x05DC = 0xDC, 0x05. */
#define USB_CFG_VENDOR_ID           0xC0, 0x16   /* TODO: собственный/разрешённый VID */
#define USB_CFG_DEVICE_ID           0xDC, 0x05   /* TODO: собственный/разрешённый PID */

/* Версия устройства (bcdDevice) */
#define USB_CFG_DEVICE_VERSION      0x00, 0x01

/*
 * Строки производителя и продукта. Формат (ASCII/транслит и длины)
 * зависит от версии V-USB — сверить с usbconfig.h/usbdrv.h.
 * Здесь пример для "vsior" и "Nano HID".
 */
#define USB_CFG_VENDOR_NAME         'v', 's', 'i', 'o', 'r'
#define USB_CFG_VENDOR_NAME_LEN     5
#define USB_CFG_DEVICE_NAME         'N', 'a', 'n', 'o', ' ', 'H', 'I', 'D'
#define USB_CFG_DEVICE_NAME_LEN     8

/* =========================================================================
 * HID: класс/подкласс/протокол интерфейса
 *
 * bInterfaceClass=3 (HID). Для boot-клавиатуры: SubClass=1, Protocol=1.
 * Альтернативы:
 *   - мышь:        SubClass=1, Protocol=2;
 *   - non-boot:    SubClass=0, Protocol=0.
 * bcdUSB/Device/Config/HID/Endpoint-дескрипторы формирует V-USB по usbconfig.h
 * (bcdUSB 0x0110, bMaxPacketSize0 8, endpoint 0x81 interrupt, wMaxPacketSize 8,
 * bInterval = USB_CFG_INTR_POLL_INTERVAL); сверить с usbdrv.c выбранной версии.
 * Длина report descriptor должна совпадать с фактическим массивом
 * (63 байта для boot-клавиатуры из descriptors-keyboard.c).
 * ========================================================================= */
#define USB_CFG_DEVICE_CLASS        0
#define USB_CFG_DEVICE_SUBCLASS     0
#define USB_CFG_INTERFACE_CLASS     3       /* HID */
#define USB_CFG_INTERFACE_SUBCLASS  1       /* boot (альтернатива: 0 — non-boot) */
#define USB_CFG_INTERFACE_PROTOCOL  1       /* keyboard (альтернативы: 2 — mouse, 0 — none) */
#define USB_CFG_HID_REPORT_DESCRIPTOR_LENGTH 63

/* =========================================================================
 * Endpoints и callback'и
 *
 * Имена и значения USB_CFG_DESCR_PROPS_* и состав callback'ов зависят
 * от версии V-USB — сверить с usbdrv.h/usbconfig.h выбранной версии.
 * ========================================================================= */
#define USB_CFG_HAVE_INTRIN_ENDPOINT    1
#define USB_CFG_HAVE_INTRIN_ENDPOINT3   0
/* bInterval interrupt IN, мс (low-speed: 10..255); имя/значение сверить с версией V-USB */
#define USB_CFG_INTR_POLL_INTERVAL      10
#define USB_CFG_IMPLEMENT_FN_WRITE      1   /* usbFunctionWrite: SET_REPORT (LED) */
#define USB_CFG_IMPLEMENT_FN_READ       0
#define USB_CFG_IMPLEMENT_FN_WRITEOUT   0

/*
 * В части версий V-USB дескрипторы HID/report отдаются через
 * USB_CFG_DESCR_PROPS_HID / USB_CFG_DESCR_PROPS_HID_REPORT и
 * usbFunctionDescriptor(). Проверить соответствующие определения в
 * выбранной версии usbconfig.h; не выдумывать значения.
 */

/* =========================================================================
 * Прерывание INT0 для D+
 *
 * Имена регистров зависят от MCU: у ATmega328PB сверить с <avr/io.h> и
 * datasheet (EICRA/EIMSK/EIFR или иные для выбранного чипа), а значения —
 * с шаблоном usbconfig.h выбранной версии V-USB. Ниже — закомментированный
 * пример без утверждения конкретных значений.
 * ========================================================================= */
/* #define USB_INTR_CFG            EICRA */
/* #define USB_INTR_CFG_SET        ((1 << ISC00) | (1 << ISC01)) */
/* #define USB_INTR_CFG_CLR        0 */
/* #define USB_INTR_ENABLE         EIMSK */
/* #define USB_INTR_ENABLE_BIT     INT0 */
/* #define USB_INTR_PENDING        EIFR */
/* #define USB_INTR_PENDING_BIT    INTF0 */
/* #define USB_INTR_VECTOR         INT0_vect */

/* =========================================================================
 * Примечания и источники
 *
 * - V-USB docs: usbconfig.h, usbdrv.h, usbdrv.c выбранной версии;
 * - ATmega328PB datasheet: выведенные GPIO, INT0, таймеры, fuse;
 * - USB 2.0: low-speed ограничения (1.5 Мбит/с, control+interrupt,
 *   wMaxPacketSize <= 8, bInterval для low-speed);
 * - см. ../references/arduino-nano-v3.md;
 * - лицензия V-USB (GPLv2/коммерческая) — проверить.
 * ========================================================================= */

#endif /* V_USB_USBCONFIG_NANO_H */
