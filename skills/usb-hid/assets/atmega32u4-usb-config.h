/*
 * atmega32u4-usb-config.h — именованные константы USB для ATmega32U4
 * (native USB 2.0 full-speed device, HID).
 *
 * Цель:
 *   - MCU: ATmega32U4 (AVR 8-бит), типовой внешний кварц 16 МГц
 *     (у плат Pro Micro 3.3V — 8 МГц);
 *   - USB: встроенный контроллер USB 2.0 full-speed (12 Мбит/с),
 *     DPRAM 1 КБ, EP0 control + EP1..EP6;
 *   - пример — HID boot-клавиатура, interrupt IN до 64 байт.
 *
 * ВАЖНО:
 *   - это вспомогательный заголовок, а НЕ полный проект;
 *   - имена регистров и битов зависят от <avr/io.h> и выбранного стека
 *     (LUFA, Arduino USB core, собственный регистровый стек) — сверить
 *     с datasheet ATmega32U4 и <avr/io.h> перед сборкой;
 *   - <avr/io.h>, <util/delay.h>, <avr/interrupt.h>, <avr/pgmspace.h> —
 *     AVR-специфичные заголовки avr-libc: подключать только в AVR-исходниках
 *     прошивки (не в host-утилитах и переносимых модулях). F_CPU (ниже)
 *     должен быть определён до подключения <util/delay.h>;
 *   - код оригинальный, написан по datasheet ATmega32U4 и спецификациям
 *     USB 2.0 / USB HID 1.11; он не является производной от GPL-примеров
 *     (в т.ч. исходников AVR-USB-DEV);
 *   - запись fuse/lock, erase и прошивка — только с явным подтверждением
 *     пользователя; конкретные байты fuse здесь не приводятся.
 *
 * Источники: datasheet ATmega32U4 (Microchip), errata ATmega32U4,
 * USB 2.0/3.x, USB HID 1.11/1.12, документация LUFA и Arduino USB core;
 * см. ../references/atmega32u4.md.
 */
#ifndef ATMEGA32U4_USB_CONFIG_H
#define ATMEGA32U4_USB_CONFIG_H

#include <stdint.h>

/*
 * F_CPU:
 *   - 16000000UL — Leonardo, Micro, Pro Micro 5V/16MHz, Teensy 2.0;
 *   - 8000000UL  — Pro Micro 3.3V/8MHz (внешний кварц 8 МГц).
 * Не переопределяйте значение жёстко, если оно уже задано сборкой;
 * при расхождении с реальным кварцем USB не заработает (PLL/тайминги).
 */
#ifndef F_CPU
#define F_CPU 16000000UL
#endif

/* =========================================================================
 * Размеры конечных точек и параметры HID
 *
 * EP0 control на ATmega32U4 — до 64 байт. Значение bMaxPacketSize0 в
 * device descriptor должно совпадать с размером EP0 (8/16/32/64; у разных
 * стеков и загрузчиков встречаются разные варианты — сверять).
 * ========================================================================= */
#define ATMEGA32U4_EP0_SIZE             64u   /* bMaxPacketSize0 <= 64 */
#define ATMEGA32U4_HID_EP_SIZE          64u   /* interrupt IN, FS: 1..64 */
#define ATMEGA32U4_HID_INTERVAL_MS      10u   /* bInterval, мс (FS: 1..255) */
#define ATMEGA32U4_HID_REPORT_MAX       8u    /* boot-клавиатура: 8 байт */

/* =========================================================================
 * Биты USB-регистров ATmega32U4
 *
 * Значения ниже соответствуют datasheet ATmega32U4 (раздел USB controller)
 * и обычно совпадают с битами из <avr/io.h> (USBE, FRZCLK, OTGPADE, UVREGE,
 * PLLE, PLOCK, PINDIV, DETACH). Перед использованием сверить с datasheet
 * и <avr/io.h> выбранной версии avr-libc; при необходимости брать биты
 * прямо оттуда, не полагаясь на числовые значения.
 *
 * UHWCON.UVREGE  — включение внутреннего USB-регулятора 3.3 В (pad regulator).
 * USBCON.USBE    — включение USB-контроллера.
 * USBCON.FRZCLK  — заморозка тактирования USB (снимается после PLL lock).
 * USBCON.OTGPADE — питание OTG/USB-площадки (pad enable).
 * PLLCSR.PINDIV  — предделитель PLL: 16 МГц -> /2, 8 МГц -> без деления.
 * PLLCSR.PLLE    — включение PLL (48 МГц для FS).
 * PLLCSR.PLOCK   — признак захвата PLL (только чтение).
 * UDCON.DETACH   — 1 = отключиться от шины, 0 = подключиться (attach).
 * ========================================================================= */
#define UHWCON_UVREGE                   (1u << 0)
#define USBCON_USBE                     (1u << 7)
#define USBCON_OTGPADE                  (1u << 4)
#define USBCON_FRZCLK                   (1u << 1)
#define PLLCSR_PLOCK                    (1u << 0)
#define PLLCSR_PLLE                     (1u << 1)
#define PLLCSR_PINDIV                   (1u << 4)
#define UDCON_DETACH                    (1u << 0)

/*
 * PINDIV для типовых частот:
 *   - 16 МГц: PLLCSR_PINDIV включается (деление на 2 до 8 МГц);
 *   - 8 МГц:  PLLCSR_PINDIV выключен (без деления).
 * Точную настройку PLL сверить с datasheet ATmega32U4 (§PLL) и
 * выбранным стеком (LUFA/USB_OPT_PLLCFG, Arduino USB core).
 */
#if (F_CPU == 16000000UL)
#define ATMEGA32U4_PLL_PINDIV_VALUE     PLLCSR_PINDIV
#elif (F_CPU == 8000000UL)
#define ATMEGA32U4_PLL_PINDIV_VALUE     0u
#else
#error "ATmega32U4 USB: поддерживаются F_CPU 16000000UL или 8000000UL; сверить кварц и PLL"
#endif

/* =========================================================================
 * Задержки инициализации USB (мс)
 *
 * Используются с _delay_ms() из <util/delay.h> только на инициализации
 * до sei(); в ISR и главном цикле блокирующие задержки недопустимы.
 * Точные значения сверить с datasheet/errata ATmega32U4.
 * ========================================================================= */
#define ATMEGA32U4_USB_REG_SETTLE_MS    1u  /* стабилизация USB-регулятора после UVREGE */
#define ATMEGA32U4_USB_DETACH_ATTACH_MS 1u  /* пауза между detach и attach через UDCON */

/* =========================================================================
 * VID/PID
 *
 * TODO: заменить на собственный или разрешённый производителем VID/PID.
 * Не использовать чужие VID/PID в продукте.
 *
 * Типовые значения, встречающиеся у плат и загрузчиков (примеры, НЕ
 * гарантия: ревизии и клоны отличаются; проверять lsusb -v):
 *   Arduino Leonardo:  2341:8036 / 2341:8037 (загрузчик/скетч — сверять),
 *                      возможен VID/PID загрузчика 2341:0036;
 *   Arduino Micro:     2341:8035 / 2341:8036;
 *   Pro Micro 3.3V/8MHz (SparkFun/клоны): 1b4f:9203 / 1b4f:9204;
 *   Pro Micro 5V/16MHz  (SparkFun/клоны): 1b4f:9205 / 1b4f:9206;
 *   Teensy 2.0:        16c0:0483 / 16c0:0485.
 * ========================================================================= */
#define ATMEGA32U4_USB_VID              0x1209u /* TODO: собственный/разрешённый VID */
#define ATMEGA32U4_USB_PID              0x0001u /* TODO: собственный/разрешённый PID */

/* Типовые VID/PID плат — только как подсказка, не для продукта:
 *   Leonardo 0x2341 / 0x8036 (загрузчик 0x2341 / 0x0036),
 *   Pro Micro 5V 0x1b4f / 0x9205; проверять `lsusb -v`. */

/* =========================================================================
 * Примечания
 *
 * - Питание USB-площадки: UHWCON.UVREGE включает внутренний регулятор
 *   3.3 В; у части плат используется внешний LDO — сверить схему.
 * - После сброса USB-контроллер выключен; порядок инициализации:
 *   UHWCON.UVREGE -> USBCON.USBE|FRZCLK -> PLLCSR (PINDIV, PLLE) ->
 *   ожидание PLOCK -> снятие FRZCLK -> attach через UDCON.
 * - Имена API и регистровые последовательности у LUFA, Arduino USB core
 *   и собственного стека различаются; сверять с их документацией.
 * - См. ../references/atmega32u4.md, ../references/firmware-mcu.md.
 * ========================================================================= */

#endif /* ATMEGA32U4_USB_CONFIG_H */
