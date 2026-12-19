# Сквозной процесс: USB-HID устройство от требований до обмена

> Практический маршрут: выбор MCU → инструменты → дескрипторы → report descriptor →
> прошивка → enumeration → инициализация на хосте → обмен отчётами → отладка и приёмка.
> Включая платы с native USB FS на ATmega32U4 (Arduino Leonardo, Pro Micro 5V/16MHz и
> 3.3V/8MHz, Teensy 2.0): встроенный USB 2.0 full-speed контроллер (DPRAM 1 КБ,
> EP0 + EP1..EP6, PLL 48 МГц), стеки LUFA/Arduino USB core, загрузчик Caterina — см.
> [`atmega32u4.md`](atmega32u4.md). И платы без native USB (Arduino Nano v3.0/ATmega328PB):
> USB-UART мост — не HID, V-USB low-speed HID — с аппаратной доработкой (см.
> [`arduino-nano-v3.md`](arduino-nano-v3.md)).

## 1. Карта этапов

| # | Этап | Что делаем | Артефакт | Критерий перехода дальше |
|---|---|---|---|---|
| 0 | Требования | Класс HID, boot/report, число отчётов, Report ID, питание, VID/PID | Короткий spec-документ | Понятно, какие поля и какой обмен нужны |
| 1 | Выбор MCU | Ядро, USB FS/HS, EP0 + interrupt IN/OUT, FIFO, тактирование, инструменты | Выбранная платформа и datasheet | Есть 48 МГц, USB device, flash/ram, программатор |
| 2 | Инструменты | Компилятор, прошиватель, HID-утилиты, монитор шины | Рабочее окружение | Сборка «мигалки» и чтение `lsusb` работают |
| 3 | Дескрипторы | Device, Configuration, Interface, HID, Endpoint, Strings | Таблицы дескрипторов в прошивке | `wTotalLength`/`wDescriptorLength` согласованы |
| 4 | Report descriptor | Usage Page/Usage, Collection, поля, размеры | Байтовый массив + разбор в hidrd | Размер отчёта = `Report Size × Report Count` |
| 5 | Прошивка | Init, EP0 state machine, HID-запросы, interrupt IN/OUT | Прошивка | Устройство отвечает на стандартные запросы |
| 6 | Enumeration | Reset, address, descriptors, SET_CONFIGURATION, SET_IDLE | Лог `usbmon`/`dmesg` | Устройство сконфигурировано без STALL |
| 7 | Host (Linux) | `lsusb -v`, hidraw/libusb, udev | Утилита/скрипт | Читается input-отчёт, hidraw создан |
| 8 | Обмен | Interrupt IN/OUT, GET/SET_REPORT, idle | Дамп обмена | Хост получает и отправляет отчёты |
| 9 | Отладка и приёмка | usbmon, Wireshark, dmesg, чек-лист | Отчёт о проверке | Все пункты чек-листа закрыты |

## 2. Этап 1 — выбор MCU и USB-периферии

Ниже — сводка типовых платформ для HID-задачи. Для AT89C5131 и C8051F320/321 сверяйтесь
с datasheet и errata производителя; для современных чипов (STM32, RP2040) приоритет у
datasheet/reference manual.

> Если у MCU нет USB device (например, ATmega328PB на Arduino Nano v3.0): USB Type-C
> на плате ведёт к USB-UART мосту (виртуальный COM-порт, не HID). Для HID нужен
> программный USB (V-USB, low-speed) с аппаратной доработкой либо плата с native USB;
> см. [`arduino-nano-v3.md`](arduino-nano-v3.md).

| Платформа | Ядро и тактирование | USB | Память и периферия | Практические заметки |
|---|---|---|---|---|
| **AT89C5131** | 80C52X2 до 40 МГц; внутренний генератор 32 МГц + ФАПЧ 48 МГц | USB 1.1/2.0 FS; EP0 32 байта FIFO; 6 программируемых EP: 1–3 по 32 байта, 4–5 64 байта ping-pong, 6 2×512 байт | 32 КБ flash, 256 Б RAM + 1 КБ XRAM, 4 КБ EEPROM (3 КБ загрузчик + 1 КБ данные), UART, SPI, PCA, 34 I/O | Классический 8-битный USB-MCU с подробной документацией на USB-модуль; удобен для отладки и обучения. Устаревший, 3,0–3,6 В, мало RAM |
| **C8051F320 / C8051F321** | CIP-51 до 25 MIPS | USB 2.0 FS: SIE, FIFO 1 КБ, встроенный трансивер и регулятор 3 В / 100 мА | 16 КБ flash, 2304 Б RAM (1 КБ + 256 Б + 1 КБ USB FIFO), 25/21 I/O, JTAG | Меньше внешних компонентов, есть отладка JTAG; инструменты Keil/Cygnal IDE |
| **AT90USB** | AVR (современные) | USB FS device, часто DFU-загрузчик | Flash/RAM зависят от модели; LUFA/ASF | AVR-микросхемы с USB-хабом (AT43320/321/324/355) — отдельные изделия; смотреть datasheet и LUFA; не путать с ATmega32U4 |
| **ATmega32U4 (Arduino Leonardo, Pro Micro 5V/16MHz, 3.3V/8MHz, Teensy 2.0)** | AVR 8-бит, 16 МГц (8 МГц у Pro Micro 3.3V) + PLL 48 МГц | USB 2.0 FS device: EP0 control + EP1..EP6, DPRAM 1 КБ, встроенный регулятор 3,3 В (`UHWCON.UVREGE`) | 32 КБ flash (включая загрузчик), 2,5 КБ SRAM, 1 КБ EEPROM; LUFA / Arduino USB core; загрузчик Caterina (Leonardo/Pro Micro) | Native USB FS HID: `bcdUSB 0x0200`, `wMaxPacketSize` до 64, `bInterval` 1..255; полноценный HID без стабилитронов/pull-up, нужен кварц для PLL; см. [`atmega32u4.md`](atmega32u4.md) |
| **FTDI FT232BM / FT245BM / FT2232BM** | Готовый мост, прошивки нет | USB ↔ UART или USB ↔ FIFO | EEPROM с VID/PID/строками | Не HID-решение: класс устройства задан FTDI. Удобно для USB-UART/FIFO, но HID-дескрипторы так не получить |
| **STM32** (F103/F0/G0/L4 и др.) | Cortex-M, 48 МГц USB от PLL | USB FS device (на части — OTG FS/HS), выделенная USB RAM, EP0 + программируемые EP | Зависит от модели | HAL/LL USB Device, TinyUSB; DFU в system memory. Смотреть datasheet, RM и AN по USB |
| **RP2040** | Dual Cortex-M0+, USB PLL 48 МГц | USB 1.1 FS device/host, встроенный PHY | 264 КБ SRAM, внешняя flash | TinyUSB (HID class), загрузка UF2 через BOOTSEL; смотреть RP2040 datasheet, раздел USB |
| **Arduino Nano v3.0 / ATmega328PB** | AVR, 16 МГц | Нет аппаратного USB; USB Type-C → USB-UART мост (CH340/FT232/CP210x/PL2303, уточнить) → виртуальный COM-порт (не HID) | 32 КБ flash, 2 КБ SRAM, 1 КБ EEPROM (по datasheet); V-USB low-speed на PD2/PD4 с доработкой | HID только через V-USB (1.5 Мбит/с, control+interrupt) или плату с native USB; см. [`arduino-nano-v3.md`](arduino-nano-v3.md) |

Критерии выбора для HID-задачи:

- есть **USB device** (не только host) и аппаратный EP0; если у MCU нет USB device
  (ATmega328PB), HID требует программного USB (V-USB) и аппаратной доработки, а
  USB-UART мост HID не даёт;
- минимум один **interrupt IN**; interrupt OUT — если нужны Output-отчёты;
- размер FIFO EP0 не меньше выбранного `bMaxPacketSize0` (у AT89C5131 FIFO EP0 = 32 байта, значит `bMaxPacketSize0` ≤ 32);
- доступен **48 МГц** для FS (внешний кварц или внутренний PLL);
- хватает flash/RAM на дескрипторы, буферы отчётов и стек;
- есть проверенный способ прошивки: USB bootloader, DFU, JTAG/SWD, UART ISP.

## 3. Этап 2 — минимальный набор инструментов

| Группа | Инструменты | Назначение |
|---|---|---|
| Сборка | Keil C51, SDCC, avr-gcc, arm-none-eabi-gcc, Clang/LLVM | Компиляция прошивки; для C — `stdint.h` и именованные константы |
| Прошивка | HBL/FLIP (AT89C5131), DFU (STM32, AT90USB), UF2 (RP2040), JTAG/SWD; `avr-gcc`/`avrdude` для ATmega328PB и ATmega32U4 | Запись и сброс; запускать только с подтверждения пользователя |
| V-USB / Arduino Nano | V-USB (исходники `usbdrv/`), `avr-gcc`/`avrdude`, [`check-arduino-nano-hid.sh`](../scripts/check-arduino-nano-hid.sh) | HID low-speed на ATmega328PB: диагностика моста/HID, сборка и прошивка только с подтверждения пользователя |
| ATmega32U4 / native USB | LUFA или Arduino USB core, `avr-gcc -mmcu=atmega32u4`/`avrdude`, `avrdude -c avr109 -p m32u4`, [`check-atmega32u4-hid.sh`](../scripts/check-atmega32u4-hid.sh) | Native USB FS HID: PLL/`UVREGE`, Caterina (двойной сброс, `/dev/ttyACM*`), диагностика `speed=12`/`bInterfaceClass=03`; прошивка только с подтверждения пользователя |
| Дескрипторы | HID Descriptor Tool (USB-IF), `hidrd`, `hid-tools` (`hid-decode`) | Генерация и разбор report descriptor |
| Хост Linux | `lsusb -v`, `dmesg`, `/dev/hidraw*`, `usbhid-dump`, `hid-recorder`, libusb | Проверка дескрипторов, чтение отчётов, управляющие запросы |
| Шина | `usbmon` + Wireshark, анализатор USB | Дамп транзакций, поиск STALL/NAK и ошибок длины |

## 4. Этап 3 — дескрипторы

Подробно — в [`hid-descriptors.md`](hid-descriptors.md). Минимальный комплект:

- **Device descriptor**: `bcdUSB`, `bMaxPacketSize0`, VID/PID, индексы строк, `bNumConfigurations=1`;
- **Configuration descriptor**: `wTotalLength` = сумма всех вложенных дескрипторов, `bmAttributes`, `bMaxPower`;
- **Interface descriptor**: `bInterfaceClass=0x03`, `bInterfaceSubClass` (0 — non-boot, 1 — boot), `bInterfaceProtocol` (0/1/2);
- **HID descriptor `0x21`**: `bcdHID`, `bCountryCode`, `bNumDescriptors=1`, `bDescriptorType=0x22`, `wDescriptorLength`;
- **Endpoint descriptor**: interrupt IN (обязателен), interrupt OUT (опционален), `wMaxPacketSize`, `bInterval`;
- **String descriptors**: язык `0x0409`, производитель, продукт, серийный номер.

Критерий перехода: `wDescriptorLength` равен фактической длине report descriptor; `wTotalLength` равен сумме длин; `wMaxPacketSize` вмещает отчёт с учётом байта Report ID.

## 5. Этап 4 — report descriptor

Подробно — в [`report-descriptor.md`](report-descriptor.md). Правила:

- каждый Main item (`Input`/`Output`/`Feature`) опирается на текущие Global-поля (`Report Size`, `Report Count`, `Logical Min/Max`, `Report ID`);
- Local-поля (`Usage`, `Usage Min/Max`) действуют только до следующего Main item;
- `Collection`/`End Collection` сбалансированы, всё описание находится внутри `Collection (Application)`;
- при использовании `Report ID` он добавляется первым байтом каждого отчёта на шине и учитывается в `wMaxPacketSize`;
- размер отчёта в байтах = `ceil(Report Size × Report Count / 8)` плюс байт Report ID (если используется).

Критерий перехода: `hidrd-convert -i hex -o spec` или `hid-decode` разбирает дескриптор без ошибок; суммарный размер Input/Output/Feature совпадает с прошивкой и хост-утилитой.

## 6. Этап 5 — минимальный состав прошивки

| Компонент | Типовые файлы/функции | Ответственность |
|---|---|---|
| Старт и тактирование | `main.c`, `clock_init()` | 48 МГц для USB, отключение watchdog, инициализация портов |
| Дескрипторы | `usb_desc.c/.h` | Device, Configuration, Interface, HID, Endpoint, Strings, Report — в flash/`code` |
| EP0 и стандартные запросы | `usb_ep0.c`: `usb_read_request()`, `usb_get_descriptor()`, `usb_set_address()`, `usb_set_configuration()` | Разбор setup-пакета, data/status stage, ZLP, STALL |
| Класс HID | `usb_hid.c`: `usb_hid_get_report()`, `usb_hid_set_report()`, `usb_hid_get_idle()`, `usb_hid_set_idle()`, `usb_hid_get_protocol()`, `usb_hid_set_protocol()` | Хранение текущего отчёта, idle rate, boot/report protocol |
| Конечные точки | `usb_ep.c`: `usb_ep_init()`, `usb_write_byte()`, `usb_read_byte()` | Настройка EP, FIFO, флаги TXRDY/TXCMPL/RXOUT/RXSETUP |
| Основной цикл | `main()` | Обработка reset/suspend/resume, вызов `usb_enumeration_process()`, заполнение interrupt IN |
| Прикладная логика | `app.c` | Кнопки/датчики/энкодер → буфер отчёта |
| V-USB (ATmega328PB) | `usbdrv/`, `usbconfig.h`, `usbFunctionSetup`, `usbFunctionWrite`, `usbSetInterrupt`, `usbPoll` | HID low-speed, control+interrupt, `usbPoll` без блокировок |

Минимальный поток (ATmega32U4: дополнительно PLL 48 МГц, `UHWCON.UVREGE`, `UDCON` attach,
`USB_GEN_vect`/`USB_COM_vect` — см. [`atmega32u4.md`](atmega32u4.md)):

1. `usb_init()` — включить USB-модуль, сбросить/подключить устройство, настроить EP0, разрешить прерывания.
2. Основной цикл ждёт флаг `RXSETUP`/прерывание EP0 и вызывает `usb_enumeration_process()`.
3. Обработчик setup читает 8 байт, определяет `bmRequestType`/`bRequest`/`wValue`/`wIndex`/`wLength`, отвечает данными или STALL.
4. После `SET_CONFIGURATION` вызывается `usb_ep_init()`: включает interrupt IN (и OUT), сбрасывает FIFO, разрешает прерывания EP.
5. Прикладная логика заполняет буфер и выставляет `TXRDY`; по прерыванию `TXCMPL` буфер готов к следующему отчёту.

## 7. Этап 6 — enumeration: что должно произойти

| Шаг | Запрос хоста | Ответ устройства | Что проверить |
|---|---|---|---|
| 1 | Bus reset | Адрес 0, EP0 активна | Сброс флагов, `usb_configuration_nb=0` |
| 2 | `GET_DESCRIPTOR` Device (первые 8 байт, затем 18) | Device descriptor | `bMaxPacketSize0` совпадает с EP0 |
| 3 | `SET_ADDRESS` | Status stage без данных | Адрес применяется после status stage |
| 4 | `GET_DESCRIPTOR` Configuration (9 байт, затем `wTotalLength`) | Полный configuration + HID + endpoints | `wTotalLength` и `bNumEndpoints` |
| 5 | `GET_DESCRIPTOR` String (по индексам) | Строки UTF-16LE | Язык `0x0409`, длины строк |
| 6 | `GET_DESCRIPTOR` HID (`wValue=0x2100`) | HID descriptor | `wDescriptorLength` |
| 7 | `GET_DESCRIPTOR` Report (`wValue=0x2200`, `wIndex=interface`) | Report descriptor | Длина и содержимое |
| 8 | `SET_CONFIGURATION` | Status stage; инициализация EP | Включаются interrupt IN/OUT |
| 9 | `SET_IDLE` (часто) | Status stage | Idle rate сохраняется, не ломает IN |
| 10 | `SET_PROTOCOL` (только boot) | Status stage | 0 — boot, 1 — report |
| 11 | Interrupt IN | Отчёты по мере готовности | Нет бесконечных NAK/STALL |

Критерий перехода: в `usbmon` нет STALL на стандартных запросах, `dmesg` показывает `hid-generic`/`usbhid`, создан `/dev/hidrawN`.

## 8. Этап 7–8 — хост Linux и обмен

Справочно (только чтение; загрузка модуля `usbmon` и монтирование `debugfs`
меняют состояние хоста, требуют root и выполняются только с подтверждения
пользователя — см. [`linux-host.md`](linux-host.md) §5.1).

```bash
# 1. Найти устройство и посмотреть дескрипторы
lsusb -d 1234:5678 -v
lsusb -t
dmesg | tail -n 50

# 2. Проверить hidraw и report descriptor
ls -l /dev/hidraw*
sudo usbhid-dump -d 1234:5678 -e descriptor
hid-decode /sys/.../report_descriptor   # или hidrd-convert

# 3. Дамп шины (модуль usbmon/debugfs должны быть уже доступны;
#    загрузка/монтирование — административно и только с подтверждения пользователя)
sudo cat /sys/kernel/debug/usb/usbmon/0u
```

Минимальная host-утилита на hidraw (чтение input-отчёта):

```c
#include <fcntl.h>
#include <stdint.h>
#include <unistd.h>

int main(void) {
    int fd = open("/dev/hidraw0", O_RDONLY | O_NONBLOCK);
    if (fd < 0) return 1;
    uint8_t report[64];
    ssize_t n = read(fd, report, sizeof(report));
    if (n > 0) {
        /* report[0] — Report ID, если он используется */
    }
    close(fd);
    return n > 0 ? 0 : 2;
}
```

Для `GET_REPORT`/`SET_REPORT`/`SET_IDLE` через libusb нужен control transfer
(`bmRequestType` `0xA1`/`0x21`), при этом kernel-драйвер `usbhid` обычно нужно
отсоединить (`libusb_detach_kernel_driver`) и заново подключить после работы.
Подробные запросы и дампы — в [`hid-requests.md`](hid-requests.md).

Критерий перехода: хост читает меняющиеся input-отчёты; feature/output-отчёт
передаётся через `SET_REPORT`; при отсутствии новых данных устройство отвечает
NAK на interrupt IN, а не STALL.

## 9. Этап 9 — отладка и типовые ошибки

| Симптом | Где смотреть | Вероятная причина | Что исправить |
|---|---|---|---|
| Устройство не появляется в `lsusb` | `dmesg`, `usbmon` | Нет 48 МГц, не включён USB-модуль, неверная полярность D+/D− | Проверить тактирование, `USBE`/`PULLUP`, reset; у ATmega32U4 — PLL/`UVREGE`/`FRZCLK`/`UDCON` |
| `device descriptor read/64, error -71` | `dmesg`, usbmon | Ошибка CRC/таймаут EP0, неверный `bMaxPacketSize0` | Сверить FIFO EP0, обработку SETUP, DIR/TXRDY; у ATmega32U4 — PLL/`UVREGE`/`USBE`/кварц 8 vs 16 МГц |
| STALL на `GET_DESCRIPTOR` | usbmon | Неизвестный тип дескриптора, неверный `wValue`/`wIndex` | Добавить обработку `HID`/`REPORT`, проверить `bmRequestType` |
| `lsusb -v` показывает неверную длину | `lsusb -v` | `wDescriptorLength`/`wTotalLength` не совпадают | Пересчитать длины, проверить little-endian |
| HID-узел не создаётся | `dmesg` | Нет interrupt IN, неверный класс/подкласс, ошибка report descriptor | Проверить `bInterfaceClass=0x03`, endpoint, `hid-decode` |
| Плата Arduino Nano видна как CH340/FT232/CP210x, hidraw нет | USB-UART мост, не HID | `lsusb -v`, `dmesg` (`ch341`/`ftdi_sio`/`cp210x`), `speed` в sysfs | Для HID нужна доработка V-USB или плата с native USB; см. [`arduino-nano-v3.md`](arduino-nano-v3.md) |
| ATmega32U4: устройство full-speed, но HID не создаётся / `speed=1.5` | `lsusb -v`, sysfs `speed`, `dmesg` | Неверный дескриптор/класс или это не native USB (V-USB/мост) | Для native FS: `speed=12`, `bInterfaceClass=03`; см. [`atmega32u4.md`](atmega32u4.md) |
| Отчёт не приходит | usbmon, hidraw | Не выставлен `TXRDY`, не разрешено прерывание EP, неверный `bInterval` | Проверить флаги EP и заполнение FIFO |
| Хост шлёт STALL/ошибку на `SET_IDLE` | usbmon | Запрос не реализован | Реализовать `SET_IDLE`/`GET_IDLE` или осознанно STALL |
| Данные «сдвинуты» | hidraw, Wireshark | Не учтён байт Report ID | Добавить ID первым байтом и в `wMaxPacketSize` |

## 10. Чек-лист приёмки

- [ ] Выбран MCU с USB device, 48 МГц и достаточным FIFO EP0 (или для ATmega328PB —
      V-USB low-speed с доработкой, мост идентифицирован, конфликта с мостом нет).
- [ ] Device/Configuration/Interface/HID/Endpoint/Strings описаны и согласованы по длинам.
- [ ] Report descriptor разбирается `hidrd`/`hid-decode`, суммы бит сходятся.
- [ ] `bInterfaceClass=0x03`, subclass/protocol соответствуют boot/non-boot.
- [ ] `bcdHID`, `wDescriptorLength`, `wMaxPacketSize`, `bInterval` корректны.
- [ ] Прошивка обрабатывает стандартные запросы и HID-запросы (или осознанно STALL).
- [ ] `lsusb -v` показывает HID-дескриптор и endpoint'ы; hidraw создан.
- [ ] Input-отчёты читаются на Linux; Output/Feature при необходимости работают.
- [ ] Дамп usbmon подтверждает отсутствие лишних STALL/ошибок.
- [ ] Для V-USB: `bcdUSB 0x0110`, `bMaxPacketSize0 8`, `wMaxPacketSize ≤ 8`, `bInterval`
      low-speed, `usbPoll` в цикле, `SET_REPORT` (LED) обработан.
- [ ] Для ATmega32U4: `speed=12`, `bcdUSB 0x0200`, `bInterfaceClass=0x03`, HID `0x21`,
      `wMaxPacketSize ≤ 64`, `bInterval` 1..255, `hidraw` создан; PLL/`UVREGE`/`UDCON`
      проверены, загрузчик Caterina или загрузчик клона идентифицирован.
- [ ] Зафиксированы VID/PID, версия и способ прошивки.

## 11. Источники

- Спецификации USB 2.0/3.x (дескрипторы, протокол, стандартные запросы), USB HID 1.11/1.12, USB HID Usage Tables.
- Документация ядра Linux: `Documentation/usb`, `Documentation/hid`, `hidraw`, `usbmon`, `usbhid`, udev/systemd.
- Документация libusb 1.0, hidapi, hid-tools, usbhid-dump, usbutils.
- Datasheet и errata конкретных MCU (AT89C5131, C8051F320/321, AT90USB, ATmega32U4, STM32, RP2040, ATmega328PB); официальные app notes MCU; TinyUSB, LUFA, Arduino USB core, HAL; документация Caterina.
- Документация V-USB (Objective Development); схемы Arduino Nano v3.0, Arduino Leonardo, Pro Micro 5V/16MHz и 3.3V/8MHz, Teensy 2.0; datasheet CH340/FT232/CP210x/PL2303.
- Datasheet/errata — приоритет при расхождении с общими описаниями.
- Смежные файлы скилла: [`hid-descriptors.md`](hid-descriptors.md),
  [`report-descriptor.md`](report-descriptor.md), [`hid-requests.md`](hid-requests.md),
  [`firmware-mcu.md`](firmware-mcu.md), [`arduino-nano-v3.md`](arduino-nano-v3.md),
  [`atmega32u4.md`](atmega32u4.md), [`SKILL.md`](../SKILL.md).
