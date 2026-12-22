/*
 * atmega32u4-hid-example.c — оригинальный скелет HID boot-клавиатуры
 * для ATmega32U4 (native USB 2.0 full-speed).
 *
 * Требует:
 *   - выбранного USB-стека (LUFA / Arduino USB core / собственный
 *     регистровый стек); имена API и функции стека зависят от него —
 *     сверить с документацией выбранной версии;
 *   - avr-libc (avr-gcc -mmcu=atmega32u4): <avr/io.h>, <avr/interrupt.h>,
 *     <util/delay.h>, <avr/pgmspace.h>; F_CPU задать под кварц
 *     (-DF_CPU=16000000UL для 16 МГц; 8000000UL для 8 МГц);
 *   - hid-common.h (константы HID);
 *   - atmega32u4-usb-config.h (константы ATmega32U4);
 *   - atmega32u4-descriptors.h (дескрипторы boot-клавиатуры).
 *
 * ВАЖНО:
 *   - это НЕ полный проект: нет сборки, компоновки, прошивки;
 *   - код оригинальный, написан по datasheet ATmega32U4 и спецификациям
 *     USB 2.0 / USB HID 1.11; не является производной от GPL-примеров
 *     (в т.ч. исходников AVR-USB-DEV);
 *   - прошивка/erase/запись fuse — только с явным подтверждением
 *     пользователя;
 *   - регистры и последовательность PLL сверить с datasheet ATmega32U4
 *     (раздел USB controller и PLL) и errata.
 *
 * Что делает пример:
 *   - раннее отключение Watchdog (секция .init3) для защиты от циклического
 *     ребута после загрузчика Caterina;
 *   - инициализация тактирования USB и PLL (16 МГц -> PINDIV -> 48 МГц);
 *     включение стабилизатора UVREGE (пауза 2 мс), USBCON (USBE|FRZCLK|OTGPADE),
 *     настройка PLL, ожидание PLOCK и снятие FRZCLK;
 *     задержка detach/attach через _delay_ms() (только на инициализации до sei());
 *   - attach/detach через UDCON;
 *   - обработчик HID class requests (GET/SET_REPORT, GET/SET_IDLE,
 *     GET/SET_PROTOCOL) — заглушка для стека;
 *   - interrupt IN буфер 8 байт (boot keyboard) + LED через SET_REPORT;
 *   - дескрипторы из atmega32u4-descriptors.h размещены в PROGMEM;
 *     при отдаче через EP0 читать их pgm_read_byte()/memcpy_P();
 *   - главный цикл: опрос кнопки и отправка отчёта при изменении.
 *
 * Источники: datasheet ATmega32U4 (Microchip), errata ATmega32U4,
 * USB 2.0/3.x, USB HID 1.11/1.12, USB HID Usage Tables, документация
 * LUFA и Arduino USB core; ../references/atmega32u4.md,
 * ../references/firmware-mcu.md, ../references/hid-requests.md.
 */
#include <avr/io.h>
#include <avr/wdt.h>
#include <avr/interrupt.h>
#include <avr/pgmspace.h>
#include <stdint.h>

#include "atmega32u4-usb-config.h"   /* F_CPU (если не задан -DF_CPU) до <util/delay.h> */
#include <util/delay.h>

#include "hid-common.h"
#include "atmega32u4-descriptors.h"

/* Подключение выбранного стека (раскомментировать нужное):
 *   LUFA:          #include <LUFA/Drivers/USB/USB.h>
 *   Arduino core:  #include <USBAPI.h>
 *   собственный:   #include "usb_stack.h"
 */
/* #include <LUFA/Drivers/USB/USB.h> */

/* =========================================================================
 * Параметры boot-клавиатуры
 * ========================================================================= */
#define REPORT_LEN_BOOT_KEYBOARD        ATMEGA32U4_HID_REPORT_MAX /* 8 байт */
#define REPORT_LEN_OUTPUT_LED           1u
#define KEYCODE_NONE                    0x00u
#define KEYCODE_A                       0x04u  /* Usage ID 'a' */
#define HID_PROTOCOL_DEFAULT            HID_PROTOCOL_REPORT
#define HID_LED_MASK                    0x1Fu  /* 5 LED-бит */

/* Проверки согласованности (C11; для C++/старых версий — no-op). */
#ifdef __cplusplus
#define AT32U4_STATIC_ASSERT(cond, msg) static_assert((cond), msg)
#elif defined(__STDC_VERSION__) && (__STDC_VERSION__ >= 201112L)
#define AT32U4_STATIC_ASSERT(cond, msg) _Static_assert((cond), msg)
#else
#define AT32U4_STATIC_ASSERT(cond, msg)
#endif

AT32U4_STATIC_ASSERT(REPORT_LEN_BOOT_KEYBOARD <= ATMEGA32U4_HID_EP_SIZE,
                     "boot report exceeds interrupt IN packet");
AT32U4_STATIC_ASSERT(REPORT_LEN_BOOT_KEYBOARD <= ATMEGA32U4_HID_REPORT_MAX,
                     "boot report exceeds configured report max");

/* =========================================================================
 * Состояние HID
 * ========================================================================= */
static uint8_t hid_report[REPORT_LEN_BOOT_KEYBOARD]; /* input-отчёт */
static uint8_t hid_led_state;                        /* output LED (1 байт) */
static uint8_t hid_idle_rate;                        /* duration из SET_IDLE */
static uint8_t hid_protocol = HID_PROTOCOL_DEFAULT;  /* boot/report */

/* =========================================================================
 * Раннее отключение Watchdog (секция .init3)
 *
 * Загрузчик Caterina (Leonardo / Pro Micro) оставляет WDT активным с таймаутом
 * ~15 мс. Сброс MCUSR и wdt_disable() в секции .init3 выполняются до инициализации
 * глобальных переменных C-рантайма и до main(), гарантируя защиту от бесконечного
 * цикла перезагрузок при наличии задержек стабилизации PLL/USB.
 * ========================================================================= */
void wdt_init(void) __attribute__((naked)) __attribute__((section(".init3")));
void wdt_init(void) {
    MCUSR = 0;
    wdt_disable();
}

/* =========================================================================
 * usb_clock_and_pll_init — тактирование USB и PLL (48 МГц)
 *
 * Последовательность по datasheet ATmega32U4:
 *   1. UHWCON.UVREGE — включить внутренний стабилизатор 3.3 В (пауза ~2 мс);
 *   2. USBCON = USBE | FRZCLK | OTGPADE — включить USB-контроллер, OTG-площадку
 *      и заморозить тактирование на время разгона PLL;
 *   3. PLLCSR: выставить PINDIV для 16 МГц (для 8 МГц — 0) и запустить PLLE;
 *   4. дождаться PLLCSR.PLOCK (PLL захвачена, 48 МГц) с таймаутом;
 *   5. снять USBCON.FRZCLK — USB-контроллер начинает тактироваться.
 * ========================================================================= */
static void usb_clock_and_pll_init(void) {
    /* 1. Внутренний регулятор 3.3 В для USB-площадки. */
    UHWCON |= UHWCON_UVREGE;

    /* Пауза стабилизации внутреннего USB-регулятора 3,3 В (~2 мс до sei()). */
    _delay_ms(2);

    /* 2. Включить USB-контроллер, OTG-площадку и заморозить USB-тактирование. */
    USBCON = (uint8_t)(USBCON_USBE | USBCON_FRZCLK | USBCON_OTGPADE);

    /* 3. Настроить PLL: предделитель по F_CPU (16 МГц -> PINDIV,
     *    8 МГц -> без деления) и включить PLL. */
    PLLCSR = (uint8_t)((PLLCSR & (uint8_t)~PLLCSR_PINDIV) |
                       ATMEGA32U4_PLL_PINDIV_VALUE |
                       PLLCSR_PLLE);

    /* 4. Дождаться захвата PLL (48 МГц). Ограничение ожидания, чтобы
     *    не зависнуть при неисправном кварце. */
    {
        uint16_t timeout = 0u;
        while ((PLLCSR & PLLCSR_PLOCK) == 0u) {
            timeout++;
            if (timeout == 0xFFFFu) {
                break; /* PLL не захватилась — проверить кварц/F_CPU/питание */
            }
        }
    }

    /* 5. Снять заморозку тактирования USB (только если PLL захвачена;
     *    при таймауте оставить FRZCLK для диагностики). */
    if ((PLLCSR & PLLCSR_PLOCK) != 0u) {
        USBCON &= (uint8_t)~USBCON_FRZCLK;
    }
}

/* =========================================================================
 * usb_attach / usb_detach — управление подключением к шине через UDCON
 *
 * UDCON.DETACH = 1 — устройство отключено от шины (detach);
 * UDCON.DETACH = 0 — устройство подключено (attach).
 * После attach хост выполнит bus reset и enumeration.
 * ========================================================================= */
static void usb_detach(void) {
    UDCON |= UDCON_DETACH;
}

static void usb_attach(void) {
    UDCON &= (uint8_t)~UDCON_DETACH;
}

/* =========================================================================
 * hid_setup_request — обработка HID class requests (заглушка для стека)
 *
 * Вход: поля setup-пакета (bmRequestType, bRequest, wValue, wIndex,
 * wLength). Возврат:
 *   0  — запрос обработан (status stage без данных);
 *  >0  — число байт для data stage IN (указатель в *data_out);
 *  <0  — STALL (неизвестный/неподдерживаемый запрос).
 *
 * Неизвестные запросы не должны вешать устройство: возвращаем STALL
 * по правилам выбранного стека (LUFA: USB_Device_ControlRequest /
 * EVENT_USB_Device_ControlRequest; Arduino: PluggableUSB).
 *
 * Запросы — по USB HID 1.11 §7.2:
 *   GET_REPORT  (0x01), GET_IDLE (0x02), GET_PROTOCOL (0x03),
 *   SET_REPORT  (0x09), SET_IDLE (0x0A), SET_PROTOCOL (0x0B).
 * ========================================================================= */
int16_t hid_setup_request(uint8_t bm_request_type, uint8_t b_request,
                          uint16_t w_value, uint16_t w_index,
                          uint16_t w_length, const uint8_t **data_out) {
    const uint8_t report_type = (uint8_t)((w_value >> 8) & 0xFFu);
    const uint8_t report_id = (uint8_t)(w_value & 0xFFu);

    (void)w_index; /* номер интерфейса HID; проверить при нескольких интерфейсах */
    if (data_out != 0) {
        *data_out = 0;
    }

    /* Все HID-запросы класса адресуются интерфейсу: bmRequestType 0xA1/0x21. */
    if (bm_request_type != HID_BM_REQUEST_TYPE_IN &&
        bm_request_type != HID_BM_REQUEST_TYPE_OUT) {
        return -1; /* STALL */
    }

    switch (b_request) {
    case HID_REQ_GET_REPORT:
        /* Input-отчёт (Report Type 0x01, без Report ID) через EP0. */
        if (report_type == HID_REPORT_TYPE_INPUT && report_id == 0u) {
            if (data_out != 0) {
                *data_out = hid_report;
            }
            return (int16_t)((w_length < REPORT_LEN_BOOT_KEYBOARD)
                                 ? w_length
                                 : REPORT_LEN_BOOT_KEYBOARD);
        }
        return -1; /* неподдерживаемый тип/ID — STALL */

    case HID_REQ_GET_IDLE:
        if (data_out != 0) {
            *data_out = &hid_idle_rate;
        }
        return 1;

    case HID_REQ_GET_PROTOCOL:
        /* Boot-устройство обязано поддерживать GET_PROTOCOL. */
        if (data_out != 0) {
            *data_out = &hid_protocol;
        }
        return 1;

    case HID_REQ_SET_REPORT:
        /* Output (LED) через control SET_REPORT; данные придут в
         * отдельном обработчике data stage выбранного стека
         * (LUFA: EVENT_USB_Device_ControlRequest + Endpoint_Read_Stream;
         * Arduino: HID_::SetReport). Здесь только разрешаем запрос. */
        if (report_type == HID_REPORT_TYPE_OUTPUT && report_id == 0u) {
            return 0;
        }
        return -1;

    case HID_REQ_SET_IDLE:
        /* wValue = (Duration << 8) | ReportID; wLength = 0. */
        hid_idle_rate = (uint8_t)((w_value >> 8) & 0xFFu);
        return 0;

    case HID_REQ_SET_PROTOCOL:
        /* wValue LSB: 0 — boot, 1 — report (USB HID 1.11 §7.2.6). */
        if ((w_value & 0xFFu) == HID_PROTOCOL_BOOT ||
            (w_value & 0xFFu) == HID_PROTOCOL_REPORT) {
            hid_protocol = (uint8_t)(w_value & 0xFFu);
            return 0;
        }
        return -1;

    default:
        return -1; /* STALL: неизвестный запрос не вешает устройство */
    }
}

/* =========================================================================
 * hid_set_output_report — приём output-отчёта (SET_REPORT, LED)
 *
 * Вызывается стеком после приёма data stage SET_REPORT(Output).
 * Возврат: 0 — принято, <0 — ошибка (STALL).
 * ========================================================================= */
int hid_set_output_report(const uint8_t *data, uint16_t len) {
    if (data == 0 || len < REPORT_LEN_OUTPUT_LED) {
        return -1;
    }
    hid_led_state = (uint8_t)(data[0] & HID_LED_MASK);
    return 0;
}

/* =========================================================================
 * Формирование 8-байтного boot-отчёта клавиатуры
 * ========================================================================= */
static void keyboard_fill_report(uint8_t *report, uint8_t key_pressed) {
    uint8_t i;
    for (i = 0u; i < REPORT_LEN_BOOT_KEYBOARD; i++) {
        report[i] = 0u;
    }
    report[0] = 0u;            /* modifiers */
    report[1] = 0u;            /* reserved */
    report[2] = key_pressed ? KEYCODE_A : KEYCODE_NONE; /* keycode 1 */
    /* report[3..7] — KEYCODE_NONE (0x00) */
}

/* =========================================================================
 * Прототипы функций стека (реализуются выбранным стеком).
 * Имена/сигнатуры зависят от стека — сверить с его документацией.
 * ========================================================================= */
extern void usb_stack_init(void);
extern void usb_stack_task(void);
extern int  usb_stack_interrupt_in_ready(void);
extern void usb_stack_send_interrupt_in(const uint8_t *data, uint8_t len);

/* =========================================================================
 * main — инициализация и главный цикл
 *
 * Блокирующие задержки — только на инициализации до sei(); в главном
 * цикле USB-стек и обработка interrupt IN обслуживаются регулярно.
 * bInterval = 10 мс (100 Гц) — период опроса; wMaxPacketSize = 64 байта
 * (FS), при этом boot-отчёт занимает 8 байт.
 * ========================================================================= */
int main(void) {
    uint8_t report[REPORT_LEN_BOOT_KEYBOARD];
    uint8_t last_report[REPORT_LEN_BOOT_KEYBOARD];
    uint8_t i;

    usb_clock_and_pll_init();
    usb_detach();
    /* Пауза между detach и attach (тайминг — по USB 2.0/стеку).
     * _delay_ms() допустим только на инициализации до sei(); в главном
     * цикле и ISR блокирующие задержки не использовать. */
    _delay_ms(ATMEGA32U4_USB_DETACH_ATTACH_MS);
    usb_attach();

    usb_stack_init();
    sei();

    keyboard_fill_report(last_report, 0u);

    for (;;) {
        uint8_t key_pressed = 0u;

        usb_stack_task();

        /* Здесь чтение кнопки/матрицы и заполнение отчёта.
         * Пример: key_pressed = (PINB & (1u << 0)) ? 0u : 1u; */
        keyboard_fill_report(report, key_pressed);

        /* Отправка только при изменении. */
        for (i = 0u; i < REPORT_LEN_BOOT_KEYBOARD; i++) {
            if (report[i] != last_report[i]) {
                break;
            }
        }
        if (i < REPORT_LEN_BOOT_KEYBOARD && usb_stack_interrupt_in_ready()) {
            for (i = 0u; i < REPORT_LEN_BOOT_KEYBOARD; i++) {
                last_report[i] = report[i];
            }
            usb_stack_send_interrupt_in(report, REPORT_LEN_BOOT_KEYBOARD);
        }
    }

    return 0;
}
