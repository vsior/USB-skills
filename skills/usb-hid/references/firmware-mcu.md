# Прошивка HID на MCU: AT89C5131 и другие платформы

> Практический конспект по прошивке USB-HID: регистры, инициализация, EP0 state machine,
> дескрипторы, interrupt endpoints и HID-запросы. Основной пример — AT89C5131,
> затем обзор C8051F320, AT90USB, ATmega32U4 (native USB FS), STM32, RP2040 и
> ATmega328PB (Arduino Nano v3.0, V-USB).

## 1. Выбор MCU и USB-периферии

| Критерий | Что проверить | Почему важно |
|---|---|---|
| USB device | Наличие device (не только host), EP0 | Без EP0 enumeration невозможен |
| Конечные точки | EP0 + interrupt IN, опционально interrupt OUT | HID обменивается через interrupt |
| FIFO EP0 | Размер ≥ `bMaxPacketSize0` | У AT89C5131 — 32 байта |
| Тактирование | 48 МГц (внешний кварц или PLL) | Требование USB FS |
| Память | Flash под код/дескрипторы, RAM под буферы | Report descriptor и строки можно держать в `code`/flash |
| Прошивка | Bootloader/DFU/JTAG/SWD/UART ISP | Обновление прошивки без программатора |
| Инструменты | Компилятор, отладчик, утилиты HID | Keil/SDCC, avr-gcc, arm-gcc, TinyUSB |

Требования AT89C5131 (по datasheet): ядро 80C52X2 до 40 МГц, 32 КБ flash,
256 Б RAM + 1 КБ XRAM, 4 КБ EEPROM (3 КБ загрузчик + 1 КБ данные), USB 1.1/2.0 FS,
встроенный генератор 32 МГц с ФАПЧ до 48 МГц, EP0 32 байта, EP1–3 по 32 байта,
EP4–5 2×64 байта ping-pong, EP6 2×512 байт ping-pong, питание ядра 3,0–3,6 В,
питание USB-модуля 3,6–5,5 В (в первой версии чипа — недоступно).

ATmega32U4 (по datasheet Microchip): AVR 8-бит до 16 МГц, 32 КБ flash (включая
загрузчик), 2,5 КБ SRAM, 1 КБ EEPROM, встроенный USB 2.0 full-speed device:
DPRAM 1 КБ, EP0 control + EP1..EP6, встроенная PLL 48 МГц, внутренний USB-регулятор
3,3 В (`UHWCON.UVREGE`), корпус TQFP-44/QFN-44. Подробнее — в
[`atmega32u4.md`](atmega32u4.md).

## 2. Тактирование и старт

| Платформа | Источник 48 МГц | Замечания |
|---|---|---|
| ATmega328PB (Arduino Nano v3.0) | Не применимо (V-USB low-speed; внешний кварц 16 МГц) | Нет аппаратного USB; `USB_CFG_CLOCK_KHZ 16000`; USB-UART мост — не HID; см. [`arduino-nano-v3.md`](arduino-nano-v3.md) |
| ATmega32U4 | Внешний кварц 16 МГц (или 8 МГц) + PLL 48 МГц | `UHWCON.UVREGE`, `USBCON.USBE`/`FRZCLK`/`OTGPADE`, `PLLCSR` (`PINDIV`, `PLLE`, `PLOCK`), `UDCON`; 16 МГц → `PINDIV`, 8 МГц — иначе (сверить datasheet); см. [`atmega32u4.md`](atmega32u4.md) |
| AT89C5131 | Внутренний генератор 32 МГц + ФАПЧ | `USBCON.SUSPCLK` останавливает 48 МГц в suspend; после reset `USBCON=0` |
| C8051F320 | Внутренний осциллятор + USB clock recovery | Нужна настройка `CLKSEL`/`OSCICN` и включение USB-модуля по datasheet |
| AT90USB | Внешний кварц 8/16 МГц + PLL | Настройка `PLLCSR`, `PLLEN` (не путать с ATmega32U4) |
| STM32 | HSE/HSI + PLL → 48 МГц на USB | Точность HSI может быть недостаточна; обычно внешний кварц |
| RP2040 | USB PLL 48 МГц (внутренний) | Настраивается SDK; USB встроенный PHY |

Порядок запуска USB на ATmega32U4 (сверить datasheet §PLL и USB controller, errata):

1. `UHWCON.UVREGE` — включить внутренний USB-регулятор 3,3 В (если он используется
   по схеме; при внешнем LDO — по схеме/стеку).
2. `USBCON |= USBE | FRZCLK` — включить USB-контроллер и заморозить тактирование.
3. `PLLCSR`: выставить `PINDIV` для 16 МГц (для 8 МГц — иная настройка) и `PLLE`.
4. Дождаться `PLLCSR.PLOCK` (захват PLL 48 МГц); предусмотреть таймаут ожидания.
5. Снять `USBCON.FRZCLK`.
6. `UDCON`: detach/attach (0 — подключение); после attach хост выполнит bus reset.
7. Настроить EP0 (control, до 64 байт), разрешить прерывания
   (`USB_GEN_vect`, `USB_COM_vect`), обработать enumeration.

Порядок инициализации на примере AT89C5131:

1. `Usb_enable()` — установить `USBCON.USBE`.
2. `Usb_detach(); delay; Usb_attach();` — переподключение к шине для запуска enumeration.
3. `usb_configuration_nb = 0` — устройство не сконфигурировано.
4. Настроить EP0: `usb_configure_endpoint(0, CONTROL | MSK_EPEN)`,
   `usb_reset_endpoint(0)`, разрешить прерывание EP0.
5. Основной цикл: обработка reset/suspend/resume и `usb_enumeration_process()`
   при появлении setup-транзакции.

## 3. USB-регистры AT89C5131

Адреса и биты — по datasheet AT89C5131. В C51 подключаются через
`sfr`; для доступа к битам удобно использовать макросы (`USBCON |= MSK_USBE` и т. п.).

| Регистр | Адрес | Бит(ы) | Имя | Назначение |
|---|---|---|---|---|
| `USBCON` | `0xBC` | 7 | `USBE` | Включение USB-модуля (сброс — отключение и сброс контроллера) |
| | | 6 | `SUSPCLK` | Остановка 48 МГц в suspend (1 — остановить) |
| | | 5 | `SDRMWUP` | Передача remote wakeup; сбрасывается программно |
| | | 4 | `DETACH` | Отключение от линии (1 — отключено) |
| | | 3 | `UPRSM` | Признак resume (только чтение) |
| | | 2 | `RMWUPE` | Разрешение remote wakeup |
| | | 1 | `CONF` | Устройство сконфигурировано (`SET_CONFIGURATION` с ненулевым значением) |
| | | 0 | `FADDEN` | Разрешение функции адресации (после `SET_ADDRESS`) |
| `USBADDR` | `0xC6` | 7 | `FEN` | Активация функции (устанавливается после приёма USB reset) |
| | | 6:0 | `UADD6:0` | USB-адрес (по умолчанию 0) |
| `USBINT` | `0xBD` | 5 | `WUPCPU` | Пробуждение ЦП (resume) |
| | | 4 | `EORINT` | Флаг окончания сброса (bus reset) |
| | | 3 | `SOFINT` | Флаг приёма SOF |
| | | 0 | `SPINT` | Флаг обнаружения suspend |
| `USBIEN` | `0xBE` | 5 | `EWUPCPU` | Разрешение прерывания resume |
| | | 4 | `EEORINT` | Разрешение прерывания reset |
| | | 3 | `ESOFINT` | Разрешение прерывания SOF |
| | | 0 | `ESPINT` | Разрешение прерывания suspend |
| `UEPNUM` | `0xC7` | — | `EPNUM` | Выбор номера EP (0..6) для доступа к `UEPCONX`, `UEPSTAX`, `UEPDATX`, `UBYCTLX` |
| `UEPCONX` | `0xD4` | 7 | `EPEN` | Включение выбранной EP |
| | | 3 | `DTGL` | Состояние data toggle (только чтение; DATA0/DATA1) |
| | | 2 | `EPDIR` | 1 — IN (передача), 0 — OUT (приём); для control не влияет |
| | | 1:0 | `EPTYPE` | `00` control, `01` isochronous, `10` bulk, `11` interrupt |
| `UEPSTAX` | `0xCE` | 7 | `DIR` | Направление control-транзакции (1 — IN, 0 — OUT) |
| | | 5 | `STALLRQ` | Запрос STALL для следующей транзакции |
| | | 4 | `TXRDY` | Буфер заполнен, готов к отправке IN |
| | | 3 | `STLCRC` / `STALLED` | STALL отправлен (control) или CRC-ошибка (iso) |
| | | 2 | `RXSETUP` | Принят setup-пакет |
| | | 1 | `RXOUT` | Принят OUT-пакет данных |
| | | 0 | `TXCMPL` | Передача завершена (получен ACK) |
| `UEPRST` | `0xD5` | 6:0 | `EP6RST..EP0RST` | Сброс FIFO соответствующей EP (установить и сбросить бит) |
| `UEPINT` | `0xF8` | 6:0 | `EP6INT..EP0INT` | Флаги прерываний EP (только чтение) |
| `UEPIEN` | `0xC2` | 6:0 | `EP6INTE..EP0INTE` | Разрешение прерываний EP |
| `UEPDATX` | `0xCF` | 7:0 | `FDAT` | Чтение/запись FIFO выбранной EP |
| `UBYCTLX` | `0xE2` | 6:0 | `BYCT6:0` | Число принятых байт пакета данных |
| `UFNUML` | `0xBA` | 7:0 | `FNUM7:0` | Младшие 8 бит номера кадра (только чтение) |
| `UFNUMH` | `0xBB` | 5/4 | `CRCOK`/`CRCERR` | Флаг корректности/ошибки CRC номера кадра |
| | | 2:0 | `FNUM10:8` | Старшие 3 бита номера кадра |

Примечания:

- В некоторых описаниях `UEPNUM` имеет биты `[1:0]`, однако EP до 6 требуют 3 бит — сверяться
  с datasheet AT89C5131 при работе с EP4–6.
- После bus reset: `USBADDR=0`, `USBCON.CONF=0`, `USBCON.FADDEN=0`, все EP кроме 0
  отключены; EP0 активна всегда.
- `DTGL` меняется аппаратно; для interrupt/bulk при смене направления или
  переинициализации EP нужно сбросить EP (`UEPRST`), чтобы начать с DATA0.
- Для control EP0 каждая `SETUP`-транзакция начинается с DATA0, стадия DATA
  использует DATA1/переключение, status — DATA1.

## 4. EP0 enumeration state machine

| Функция | Когда вызывается | Что делает |
|---|---|---|
| `main()` | Старт | `usb_init()`, `usb_connected = TRUE`, бесконечный цикл |
| `usb_init()` | До цикла | Настройка тактирования, `Usb_enable()`, detach/attach, EP0, прерывания, `usb_configuration_nb=0` |
| `usb_enumeration_process()` | При `RXSETUP`/прерывании EP0 | `Usb_select_ep(0)`, `usb_read_request()` |
| `usb_read_request()` | Известен setup | Читает 8 байт setup, разбирает `bmRequestType`/`bRequest`/`wValue`/`wIndex`/`wLength`, `switch` |
| `usb_get_descriptor()` | `GET_DESCRIPTOR` | Определяет тип, выбирает буфер и длину, режет на пакеты `EP_CONTROL_LENGTH`, шлёт ZLP при необходимости |
| `usb_set_address()` | `SET_ADDRESS` | Status stage, затем запись адреса в `USBADDR` с битом `FEN` |
| `usb_set_configuration()` | `SET_CONFIGURATION` | `usb_configuration_nb = wValue`, `usb_ep_init()` при ненулевом значении |
| `usb_ep_init()` | После `SET_CONFIGURATION` | Настройка EP1..EPn: `UEPCONX`, `UEPRST`, `UEPIEN` |
| `usb_configuration` | Статическая таблица | Configuration + Interface + HID + Endpoint дескрипторы |

Коды запросов в типовой реализации: `GET_STATUS_DEVICE=0x8000`,
`SET_ADDRESS=0x0005`, `GET_DESCRIPTOR_DEVICE=0x8006`,
`GET_DESCRIPTOR_INTERF=0x8106`, `SET_CONFIGURATION=0x0009`,
`GET_CONFIGURATION=0x8008`, `GET_REPORT=0xA101` и др. — это
`(bmRequestType << 8) | bRequest`.

Типовой `usb_get_descriptor()`:

1. Прочитать `wValue`: младший байт — индекс, старший — тип дескриптора.
2. `switch (descriptor_type)`:
   - `DEVICE (0x01)` → `usb_device_descriptor`;
   - `CONFIGURATION (0x02)` → `usb_configuration` (весь блок);
   - `STRING (0x03)` → выбор по индексу (`LANG_ID`, `MAN_INDEX`, `PRD_INDEX`, `SRN_INDEX`);
   - `HID (0x21)` → `usb_configuration.hid`;
   - `REPORT (0x22)` → `HIDReport.rep`;
   - иначе — `STALL()`.
3. Прочитать `wIndex` (для строк — язык) и `wLength`.
4. Если `wLength > data_to_transfer`, отправлять `data_to_transfer`, иначе `wLength`.
5. Если длина кратна `bMaxPacketSize0`, запомнить необходимость ZLP (`zlp = TRUE`).
6. Выставить `DIR=1`, сбросить `RXSETUP`, отправлять пакеты, ждать `TXCMPL`,
   при `RXOUT` (хост прервал) завершить передачу.

## 5. Дескрипторы и HID-запросы в прошивке

Таблицы дескрипторов:

- `usb_device_descriptor` — 18 байт;
- `usb_configuration` — структура с `cfg`, `ifc`, `hid`, `ep1` (и `ep2` для OUT);
- строки: `usb_manufacturer`, `usb_product`, `usb_serial_number`, `usb_language`;
- `HIDReport.rep[]` — report descriptor, длина `SIZE_OF_REPORT`;
- `CONF_LENGTH` — `wTotalLength`, должен совпадать с суммой.

Обработка HID-запросов (USB HID 1.11 §7.2):

| Запрос | Минимум в прошивке | Хранение состояния |
|---|---|---|
| `GET_REPORT` | Вернуть текущий input/feature-буфер (или STALL, если не поддерживается) | `uint8_t hid_report[...]` |
| `SET_REPORT` | Принять output/feature, обновить буфер | `hid_report[]` |
| `GET_IDLE` | Вернуть `hid_idle_rate` (1 байт) | `uint8_t idle[256]` или один байт |
| `SET_IDLE` | Сохранить duration для Report ID (0 — все) | `uint8_t idle` |
| `GET_PROTOCOL` | Вернуть `0`/`1` (только boot) | `uint8_t protocol` |
| `SET_PROTOCOL` | Установить `0`/`1`, переключить обработку отчётов | `uint8_t protocol` |

Для `SET_IDLE` с `ReportID=0` применяйте значение ко всем отчётам; для
неизвестного ID — STALL. Idle rate не заменяет периодический опрос: он задаёт,
как часто устройство повторяет отчёт при отсутствии изменений.

## 6. Interrupt IN/OUT, буферы и `bInterval`

| Параметр | Где задаётся | Типичные значения | Замечания |
|---|---|---|---|
| `wMaxPacketSize` | Endpoint descriptor | 8, 16, 32, 64 (FS) | Должен вмещать отчёт (+ Report ID) |
| `bInterval` | Endpoint descriptor | 1–10 мс для FS | Период опроса; не путать с idle rate |
| `bEndpointAddress` | Endpoint descriptor | `0x81` IN, `0x02` OUT | Бит 7 — направление |
| `bmAttributes` | Endpoint descriptor | `0x03` | Interrupt |
| `UEPCONX` | `usb_ep_init()` | `INTERRUPT_IN`/`INTERRUPT_OUT` \| `MSK_EPEN` | Бит 2 — направление, биты 1:0 — тип |
| `UEPIEN` | `usb_ep_init()` | бит EPn | Разрешение прерывания EP |
| FIFO | `UEPDATX` + `UBYCTLX` | до 32/64/512 байт | Не переполнять; проверять `TXRDY` |

Передача через interrupt IN:

1. Прикладная логика заполняет буфер (например, `Fill_EP1_FIFO()`).
2. Проверить, что EP сконфигурирована и не находится в suspend.
3. `Usb_select_ep(1)`; записать байты в `UEPDATX`; выставить `TXRDY`.
4. По прерыванию `TXCMPL` (или флагу `UEPINT`) сбросить флаг и подготовить
   следующий отчёт.

Приём через interrupt OUT:

1. Настроить EP как interrupt OUT (`EPDIR=0`).
2. По флагу `RXOUT` прочитать `UBYCTLX` байт из `UEPDATX`.
3. Сбросить `RXOUT` программно.
4. Если данные не готовы к приёму — не выставлять готовность (хост получит NAK),
   но не STALL: NAK — штатное управление потоком.

## 7. Другие платформы

### C8051F320 / C8051F321

- Ядро CIP-51 до 25 MIPS, 16 КБ flash, 2304 Б RAM, USB 2.0 FS SIE + FIFO 1 КБ.
- Встроенный трансивер и регулятор 3 В / 100 мА.
- Отладка и программирование через JTAG.
- Инициализация USB и дескрипторы — по аналогии с HID-примерами Silicon Labs
  (USBXpress/HID); регистры и порядок инициализации смотреть в datasheet и
  официальных app notes.

### AT90USB

- AVR с USB FS device; часто есть DFU-загрузчик и готовые стеки LUFA/ASF.
- Плюсы: большой выбор примеров HID, отладка через USB/ISP.
- AVR-микросхемы с USB-хабом (AT43320/321/324/355) — отдельные изделия;
  при расхождении ориентироваться на datasheet и LUFA.
- Не путать регистры/набор endpoint'ов AT90USB с ATmega32U4 — сверить datasheet.

### ATmega32U4 (Arduino Leonardo / Pro Micro / Teensy 2.0)

- AVR 8-бит до 16 МГц, 32 КБ flash (включая загрузчик), 2,5 КБ SRAM, 1 КБ EEPROM;
  встроенный USB 2.0 FS device: DPRAM 1 КБ, EP0 control + EP1..EP6, PLL 48 МГц,
  внутренний USB-регулятор 3,3 В (`UHWCON.UVREGE`).
- Стеки: LUFA (класс `HID_Device`, `USB_Init`, `USB_USBTask`,
  `HID_Device_ProcessHIDReport`), Arduino USB core (`USBAPI.h`, `PluggableUSB`,
  `HID.h`), собственный регистровый стек; TinyUSB **не поддерживает** AVR.
- Тактирование: 16 МГц (`F_CPU=16000000UL`, `PLLCSR.PINDIV`) или 8 МГц
  (Pro Micro 3.3V, иная настройка PLL — сверить datasheet/LUFA).
- Дескрипторы: `bcdUSB 0x0200`, `bMaxPacketSize0` 8/16/32/64 (зависит от стека/
  загрузчика), `bInterfaceClass=0x03`, HID `0x21`, report `0x22`, interrupt IN
  `0x81`, `wMaxPacketSize` 1..64 (FS), `bInterval` 1..255 (типично 1..10).
- Загрузчик Caterina (Leonardo/Pro Micro): двойной сброс, окно около 8 с,
  `/dev/ttyACM*`, `avrdude -c avr109 -p m32u4`; у клонов загрузчик может быть
  другим (DFU/собственный).
- Полный справочник, схема, PLL/fuse, PLL-регистры и диагностика —
  [`atmega32u4.md`](atmega32u4.md); шаблоны —
  [`../assets/atmega32u4-usb-config.h`](../assets/atmega32u4-usb-config.h),
  [`../assets/atmega32u4-descriptors.h`](../assets/atmega32u4-descriptors.h),
  [`../assets/atmega32u4-hid-example.c`](../assets/atmega32u4-hid-example.c).

### STM32 (HAL/LL + TinyUSB)

- Cortex-M; USB FS device (на части — OTG FS/HS), выделенная USB RAM.
- EP0 + программируемые EP, поддержка double-buffered режимов.
- Порядок инициализации: тактирование USB 48 МГц → включение PHY/BVBOR →
  настройка EP0 → прерывания → `SET_CONFIGURATION` → EPx →
  прикладной цикл (HID class).
- DFU-загрузчик в system memory (BOOT0/BOOT1), обновление через USB DFU.
- Проверять reference manual на предмет адресов USB-регистров и errata.

### RP2040 (TinyUSB)

- Dual Cortex-M0+, встроенный USB 1.1 FS PHY, 264 КБ SRAM.
- TinyUSB: класс `hid_device`, описание дескрипторов в `tusb_config.h` и
  `usb_descriptors.c`, обработка `tud_hid_report()`/`tud_hid_set_report_cb()`.
- Загрузка UF2 через BOOTSEL (кнопка при сбросе) — без отдельного программатора.
- Смотреть RP2040 datasheet (раздел USB) и документацию TinyUSB.

### ATmega328PB / Arduino Nano v3.0 (V-USB)

- AVR, 16 МГц, 5 В, 32 КБ flash, 2 КБ SRAM, 1 КБ EEPROM (по datasheet);
  аппаратного USB-контроллера **нет**.
- USB Type-C на плате подключён к **USB-UART мосту** (типовой CH340/FT232/CP210x/PL2303 —
  уточнять по маркировке и схеме): это виртуальный COM-порт, но **не HID**.
- Настоящий HID возможен только через **V-USB** (USB 1.1 low-speed, 1.5 Мбит/с) с
  аппаратной доработкой: D+ на PD2/INT0 (Arduino D2), D− на PD4 (D4), pull-up 1.5 кОм
  с D− на 3.3 В, стабилитроны 3.6 В, кварц 16 МГц, отключение линий моста от Type-C
  (или отдельный USB-разъём).
- Ограничения low-speed: только control и interrupt, `wMaxPacketSize ≤ 8`, `bInterval`
  обычно 10–255 мс; `usbPoll()` часто, без длинных ISR/`delay()`.
- Подробности, схема, fuse/загрузчик, HID-запросы и диагностика — в
  [`arduino-nano-v3.md`](arduino-nano-v3.md); шаблоны —
  [`../assets/v-usb-usbconfig-nano.h`](../assets/v-usb-usbconfig-nano.h) и
  [`../assets/v-usb-hid-nano-example.c`](../assets/v-usb-hid-nano-example.c).

### FTDI FT232BM / FT245BM

- Готовый мост USB ↔ UART (FT232BM) или USB ↔ FIFO (FT245BM), прошивки нет.
- Класс устройства задан FTDI; HID-интерфейс так не получить.
- Удобно для USB-UART/FIFO и D2XX-программирования на хосте.
- EEPROM задаёт VID/PID, строки и конфигурацию; утилиты FTDI — для настройки.

## 8. DFU и bootloader кратко

| Платформа | Вход в загрузчик | VID/PID загрузчика | Замечания |
|---|---|---|---|
| Arduino Nano v3.0 (ATmega328PB) | UART bootloader (Optiboot) через USB-UART мост; ISP/ICSP | VID/PID моста (CH340/FT232/CP210x/PL2303) | V-USB не активен в загрузчике; проверить совместимость загрузчика с 328PB; fuse/lock — по datasheet |
| ATmega32U4 / Leonardo / Pro Micro | Caterina: двойной сброс, окно около 8 с; ICSP как альтернатива | VID/PID загрузчика с оговоркой (проверять `lsusb -v`; у Leonardo часто `2341:8036`/`2341:0036`, у клонов иное) | `avrdude -c avr109 -p m32u4 -P /dev/ttyACM*`; после сброса — CDC ACM (не HID); у клонов Pro Micro загрузчик может отличаться (DFU/собственный); при 8 МГц PLL иначе; fuse — только с подтверждением |
| AT89C5131 | HBL: замыкание P2 (VREF) и удержание K2/K3 при подключении/сбросе | `0x03EB` / `0x2FFD` (см. datasheet AT89C5131) | FLIP (Jungo) или ER-Tronik; HBL занимает старшие 3 КБ EEPROM |
| STM32 | BOOT0=1 или программный переход | STM32 DFU (`0x0483` / `0xDF11`) | `dfu-util`; не запускать без явного подтверждения |
| AT90USB | Аппаратный загрузчик/DFU, кнопка | Зависит от платы | `dfu-programmer`/FLIP |
| RP2040 | Удержание BOOTSEL при подключении | `0x2E8A` / `0x0003` (bootrom) | UF2-файл копируется в USB-диск |
| C8051F320 | JTAG | — | Silicon Labs IDE/Keil |

Правила безопасности: не запускать erase/DFU/прошивку без подтверждения
пользователя; перед прошивкой сохранять VID/PID и текущую конфигурацию.

## 9. Типовые ошибки прошивки

| Ошибка | Признак | Исправление |
|---|---|---|
| Плата видна как CH340/FT232/CP210x, HID нет | В `lsusb` VID/PID моста, драйвер `ch341`/`ftdi_sio`/`cp210x`, `/dev/ttyUSB*` | Это USB-UART мост, не HID; для HID нужна доработка V-USB или плата с native USB; см. [`arduino-nano-v3.md`](arduino-nano-v3.md) |
| V-USB не определяется | Нет устройства в `lsusb`, `dmesg` без `new low-speed USB device` | Проверить D+/D− (PD2/PD4), pull-up 1.5 кОм с D− на 3.3 В, стабилитроны 3.6 В, кварц 16 МГц, fuse, `USB_CFG_CLOCK_KHZ` |
| Таймауты/ошибки enumeration V-USB | `dmesg`: `device descriptor read/64, error` | `usbPoll()` часто, без `delay()`/длинных ISR; проверить частоту и `usbconfig.h`; сверить версию V-USB |
| HID есть, но отчёт не приходит/неверная длина | Нет `hidraw`, или отчёт обрезан | `wMaxPacketSize ≤ 8` для low-speed, `bInterval` low-speed, `usbInterruptIsReady()`/`usbSetInterrupt()`; LED — через `SET_REPORT` + `usbFunctionWrite` |
| Конфликт с USB-UART мостом | Устройство «мигает»/нестабильно, ошибки шины | Нельзя держать мост и V-USB на одних D+/D−; разорвать линии моста или отдельный разъём |
| Нет 48 МГц / не включён USB | Устройство не видно в `lsusb` | Проверить `USBCON.USBE`, PLL/кварц |
| `bMaxPacketSize0` > FIFO EP0 | Ошибка enumeration | Ограничить 32 для AT89C5131 |
| EP0 не отвечает на setup | Timeout/-71 | Проверить `RXSETUP`, `DIR`, `TXRDY`, порядок байт `wLength` |
| Нет ZLP при кратной длине | Хост считает передачу незавершённой | Отправлять ZLP, если длина кратна `bMaxPacketSize0` |
| EP1 не передаёт | Нет interrupt IN | Проверить `UEPCONX` (тип/направление/`EPEN`), `UEPIEN`, `TXRDY` |
| STALL на `SET_IDLE` | Хост ругается при инициализации | Реализовать `SET_IDLE`/`GET_IDLE` |
| Забыт `UEPRST` | Нет передачи/сдвиг data toggle | Сбрасывать EP при инициализации и смене конфигурации |
| `wTotalLength` не совпадает | `lsusb -v` неверно разбирает | Пересчитать сумму дескрипторов |
| Строки/дескрипторы в RAM | Не хватает памяти | Держать в `code`/flash (`const` в нужной секции) |
| ATmega32U4: USB не видно в `lsusb`, `dmesg` `device descriptor read/64, error -71` | Не включены `UHWCON.UVREGE`, `USBCON.USBE`/`FRZCLK`, PLL не настроена или не захвачена (`PLOCK`), неверный кварц/`F_CPU` (8 vs 16 МГц) | Проверить последовательность PLL/`UVREGE`/`FRZCLK`, снять `FRZCLK` после `PLOCK`, сверить кварц и `F_CPU`, `UDCON` attach, `bMaxPacketSize0` |
| ATmega32U4: Caterina не входит в загрузчик | Не выполнен двойной сброс, истекло окно (~8 с), у клона другой загрузчик | Двойной сброс, `dmesg` (`cdc_acm`, `ttyACM`), `/dev/ttyACM*`, `avrdude -c avr109 -p m32u4`; для клона — документация его загрузчика |
| ATmega32U4: `wMaxPacketSize` больше 64 | Некорректно для USB FS | Для FS interrupt 1..64 байт; для boot-клавиатуры достаточно 8; проверить `lsusb -v` |
| ATmega32U4: `F_CPU` не совпадает с кварцем (8/16 МГц) | Неверная PLL, USB не работает | Выставить `F_CPU` по реальному кварцу; `PINDIV` только для 16 МГц (сверить datasheet/LUFA) |

## 10. Чек-лист

- [ ] Тактирование USB 48 МГц работает до инициализации EP.
- [ ] `bMaxPacketSize0` ≤ размера FIFO EP0.
- [ ] EP0 корректно обрабатывает setup, DATA и status stage, шлёт ZLP.
- [ ] `GET_DESCRIPTOR` отдаёт Device, Configuration, String, HID (`0x21`), Report (`0x22`).
- [ ] `SET_ADDRESS`/`SET_CONFIGURATION` обновляют состояние и включают EP.
- [ ] `usb_ep_init()` настраивает interrupt IN/OUT и разрешает прерывания EP.
- [ ] Обработчики HID-запросов проверяют `wValue`/`wIndex`/`wLength`.
- [ ] `SET_IDLE` сохраняет duration и не ломает interrupt IN.
- [ ] Unknown requests → STALL; отсутствие данных в IN → NAK.
- [ ] Буферы отчётов соответствуют report descriptor и `wMaxPacketSize`.
- [ ] Для Arduino Nano v3.0/ATmega328PB: мост идентифицирован (не HID); V-USB low-speed —
      `bcdUSB 0x0110`, `bMaxPacketSize0 8`, `wMaxPacketSize ≤ 8`, `bInterval` low-speed,
      `usbPoll()` в цикле, `SET_REPORT` (LED) обработан, конфликта с мостом нет.
- [ ] Для ATmega32U4: PLL 48 МГц захвачена (`PLOCK`), `UVREGE`/`USBE`/`FRZCLK` и
      `UDCON` attach настроены; `F_CPU` соответствует кварцу (8/16 МГц); дескрипторы
      `bcdUSB 0x0200`, `wMaxPacketSize ≤ 64`, `bInterval` 1..255; загрузчик Caterina
      (двойной сброс, `/dev/ttyACM*`, `avrdude -c avr109`) или загрузчик клона проверен.
- [ ] Прошивка не запускает erase/DFU/запись fuse без команды пользователя.

## 11. Источники

- Datasheet и errata AT89C5131 (Atmel), C8051F320/321 (Silicon Labs), AT90USB (Atmel),
  ATmega32U4 (Microchip) и errata, STM32 reference manual, RP2040 datasheet,
  ATmega328PB datasheet (Microchip), официальные app notes MCU.
- TinyUSB docs, LUFA docs, Arduino USB core docs, документация Caterina,
  STM32 HAL/LL docs, документация V-USB (Objective Development).
- Схемы Arduino Nano v3.0, Arduino Leonardo, Pro Micro 5V/16MHz и 3.3V/8MHz, Teensy 2.0;
  datasheet CH340/FT232/CP210x/PL2303.
- Спецификации USB 2.0/3.x, USB HID 1.11/1.12, USB HID Usage Tables.
- Документация ядра Linux: `Documentation/usb`, `Documentation/hid`, `hidraw`, `usbmon`, `usbhid`.
- Смежные файлы: [`end-to-end.md`](end-to-end.md), [`hid-descriptors.md`](hid-descriptors.md),
  [`report-descriptor.md`](report-descriptor.md), [`hid-requests.md`](hid-requests.md),
  [`arduino-nano-v3.md`](arduino-nano-v3.md), [`atmega32u4.md`](atmega32u4.md).
