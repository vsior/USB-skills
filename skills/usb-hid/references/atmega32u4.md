# ATmega32U4 (Arduino Leonardo / Pro Micro / Teensy 2.0): native USB FS HID

> Справочник по ATmega32U4 с встроенным USB 2.0 full-speed device-контроллером:
> характеристики MCU, типовые платы и их VID/PID, USB-стеки (LUFA, Arduino USB core,
> собственный регистровый), отличие от V-USB/ATmega328PB, дескрипторы HID, endpoint'ы
> и DPRAM, тактирование/PLL, fuse/загрузчик Caterina, подключение Micro-USB/Type-C,
> прошивка, диагностика на Linux и чек-лист. Конкретные VID/PID, fuse и разводка
> зависят от платы/ревизии/клона и требуют проверки по схеме и `lsusb -v`.

## 1. Назначение и границы

Что покрывает справочник:

- идентификацию ATmega32U4 и типовых плат (Leonardo, Micro, Pro Micro, Teensy 2.0,
  клоны с Type-C) с оговорками по VID/PID и ревизиям;
- отличия native USB 2.0 full-speed (12 Мбит/с) от V-USB low-speed и USB-UART моста;
- обзор USB-стеков: LUFA, Arduino USB core, TinyUSB (не для AVR) и собственный
  регистровый стек;
- регистры USB-контроллера ATmega32U4, DPRAM 1 КБ, EP0 + EP1..EP6, `UECFG1X`,
  `UEINTX`, векторы `USB_GEN_vect`/`USB_COM_vect`;
- заголовочные файлы avr-libc для USB-стека (`<avr/io.h>`, `<util/delay.h>`,
  `<avr/interrupt.h>`, `<avr/pgmspace.h>`) и их ограничения;
- дескрипторы HID для full-speed: `bcdUSB 0x0200`, `bMaxPacketSize0`,
  `bInterfaceClass=0x03`, HID `0x21`, report `0x22`, interrupt IN `0x81`,
  `wMaxPacketSize` до 64, `bInterval`, boot keyboard/mouse;
- тактирование 16/8 МГц, PLL 48 МГц, `UHWCON`/`USBCON`/`PLLCSR`/`UDCON`,
  fuse/lock и загрузчик Caterina (двойной сброс, `avrdude -c avr109`);
- подключение Micro-USB/Type-C, CC pull-down 5.1 кОм, 3.3 В LDO, платы с зарядкой;
- прошивку (`avr-gcc -mmcu=atmega32u4`, `avrdude`, ISP/ICSP, возможный DFU/JTAG);
- диагностику на Linux (`lsusb -v`, sysfs, hidraw, dmesg, usbmon, hid-tools);
- типовые проблемы и чек-лист.

Что НЕ покрывает:

- полный проект на LUFA/Arduino core и сборку библиотек — только константы,
  дескрипторы и скелет;
- гарантированную электрическую схему конкретной платы/клона: ревизии и клоны
  различаются разводкой D+/D−, CC-резисторами, LDO, загрузчиком и VID/PID;
- ATmega328PB / V-USB low-speed — см. [`arduino-nano-v3.md`](arduino-nano-v3.md);
- CDC ACM / виртуальный COM-порт на ATmega32U4 (Caterina, USB-CDC) — будущий
  `usb-cdc`; DFU — будущий `usb-firmware-mcu`;
- протокол шины и общие USB-дескрипторы без HID-специфики — отдельные скиллы
  (`usb-bus-protocol`, `usb-descriptors`).

> **Проверять чип и плату.** Не все платы с разъёмом USB на ATmega32U4 одинаковы:
> встречаются клоны с другим кварцем (8/16 МГц), другим загрузчиком (Caterina,
> DFU, собственный) и другими VID/PID. Сверяться с datasheet ATmega32U4, errata,
> схемой платы и `lsusb -v`.

## 2. Характеристики MCU (ATmega32U4)

По datasheet Microchip ATmega32U4 (при расхождении приоритет у datasheet и errata):

| Параметр | Значение |
|---|---|
| Ядро | AVR, 8-бит (megaAVR) |
| Тактовая частота | до 16 МГц (типовой кварц 16 МГц; у Pro Micro 3.3V — 8 МГц) |
| Питание | 2,7–5,5 В (по datasheet); USB-тракт и платы обычно 5 В или 3,3 В |
| Flash | 32 КБ (включая секцию загрузчика) |
| SRAM | 2,5 КБ |
| EEPROM | 1 КБ |
| USB-контроллер | Встроенный USB 2.0 full-speed (12 Мбит/с) device: DPRAM 1 КБ, EP0 control + EP1..EP6 |
| PLL | Встроенная PLL 48 МГц от 16 МГц (с предделителем) или 8 МГц (сверить datasheet) |
| USB-регулятор | Внутренний регулятор 3,3 В (`UHWCON.UVREGE`), конденсатор `UCAP` на выводе регулятора (сверить схему) |
| Периферия | JTAG, TWI, SPI, USART, таймеры, ADC, PWM, аналоговый компаратор, watchdog |
| Корпус | TQFP-44 / QFN-44 (маркировка и выводы сверять с datasheet) |
| Отладка/прошивка | ISP/ICSP, JTAG, USB-загрузчик (Caterina и др.), возможен DFU |

Примечания:

- `UCAP` — вывод внешнего конденсатора внутреннего USB-регулятора; номинал и
  наличие смотреть в datasheet и схеме платы.
- Точные максимальные размеры endpoint'ов, кодирование `UECFG1X` и число
  доступных режимов сверить с datasheet ATmega32U4; **не путать с AT90USB**
  (у AT90USB другой набор endpoint'ов и регистров).
- Встроенный USB-контроллер не требует внешних стабилитронов и pull-up на D−,
  как V-USB, но для PLL нужен точный кварц (16 или 8 МГц).

## 3. Платы на ATmega32U4

| Плата | Частота / питание | USB | Типовые VID:PID (проверять `lsusb -v`!) | Загрузчик / заметки |
|---|---|---|---|---|
| Arduino Leonardo | 16 МГц, 5 В | Micro-USB, native FS | `2341:8036` / `2341:8037` (загрузчик/скетч — сверять); встречается `2341:0036` | Caterina; двойной сброс; ICSP |
| Arduino Micro | 16 МГц, 5 В | Micro-USB, native FS | `2341:8035` / `2341:8036` (сверять) | Caterina; компактный корпус |
| Pro Micro 5V/16MHz (SparkFun/клоны) | 16 МГц, 5 В | Micro-USB, native FS | `1b4f:9205` / `1b4f:9206` (часто; у клонов иные — сверять) | Caterina или клон-загрузчик; ICSP |
| Pro Micro 3.3V/8MHz (SparkFun/клоны) | 8 МГц, 3,3 В | Micro-USB, native FS | `1b4f:9203` / `1b4f:9204` (часто; сверять) | PLL настраивается иначе; проверить LDO/питание |
| Teensy 2.0 | 16 МГц, 5 В | Mini/Micro-USB, native FS | `16c0:0483` / `16c0:0485` (сверять) | Загрузчик Teensy (HalfKay), не Caterina; кнопка программирования |
| Клоны «Pro Micro Type-C» | 16 МГц или 8 МГц, 5 В/3,3 В | Type-C, native FS | Зависят от клона; часто `1b4f:*` или собственные | Проверить CC pull-down 5.1 кОм на CC1/CC2, разводку D+/D−, наличие 3.3 В LDO, загрузчик |

Что уточнить по схеме и `lsusb -v`:

| Вопрос | Почему важно |
|---|---|
| Какой кварц: 16 МГц или 8 МГц | От этого зависит `F_CPU`, `PLLCSR.PINDIV` и настройка PLL; при ошибке USB не заработает |
| Какой VID/PID у загрузчика и у скетча | Загрузчик и приложение могут иметь разные VID/PID; не хардкодить «типовые» |
| Какой загрузчик: Caterina, DFU, собственный | Отличаются способ входа (двойной сброс/кнопка), окно и утилита прошивки |
| Есть ли CC pull-down 5.1 кОм на CC1/CC2 | Для Type-C без них хост может не подать VBUS/данные |
| Куда идут D+/D− и есть ли ESD/последовательные резисторы | Проверить разводку и защиту линий |
| Откуда 3,3 В: внутренний `UVREGE` или внешний LDO | Влияет на `UHWCON.UVREGE`, питание и совместимость с 3,3 В/5 В |
| Есть ли зарядка (TP4056 и подобные) | Возможен конфликт зарядки и USB-данных, обратное питание |
| Как разведён `UCAP` | Номинал конденсатора и наличие — по datasheet и схеме |
| Распиновка ICSP/JTAG | Сверить с datasheet и схемой конкретной платы |

## 4. USB-стеки для ATmega32U4

| Стек | Лицензия (проверять в репозитории) | API / особенности | Применимость |
|---|---|---|---|
| **LUFA** (Lightweight USB Framework for AVRs) | MIT-подобная (проверить `LICENSE` в репозитории LUFA) | Класс `HID_Device`; `USB_Init()`, `USB_USBTask()`, `HID_Device_ProcessHIDReport()`; дескрипторы `USB_Descriptor_Device_t`, `USB_Descriptor_Configuration_t`; опции `USB_OPT_REG_ENABLED`, `USB_OPT_PLLCFG` (имена и опции сверить с docs выбранной версии) | Основной вариант для ATmega32U4; HID device, CDC, DFU и др. |
| **Arduino USB core** | Обычно LGPL-2.1 (проверить лицензию ядра Arduino) | `USBAPI.h`, `PluggableUSB`, `HID.h`; классы `Keyboard`, `Mouse`, `Joystick`; `USB_VID`/`USB_PID` в `boards.txt` | Быстрый старт на Leonardo/Pro Micro в Arduino IDE; ограниченная гибкость дескрипторов |
| **TinyUSB** | MIT | `tusb_config.h`, `usb_descriptors.c`, класс `hid_device` | **Не поддерживает AVR/ATmega32U4** — неприменим; использовать для RP2040/STM32 и др. |
| **Собственный регистровый стек** | Зависит от источника; примеры AVR-USB-DEV — GPL-3/AGPL-3 (проверить лицензию; для закрытого продукта не подходит) | Прямая работа с `USBCON`, `UENUM`, `UECONX`, `UECFG0X/1X`, `UEINTX`, `UEDATX` | Учебный/диагностический вариант; для продукта предпочтительнее LUFA/Arduino core |

> **Лицензии.** Перед копированием или использованием стека проверить его лицензию
> в исходном репозитории. Исходники AVR-USB-DEV распространяются под GPL-3/AGPL-3
> и не должны копироваться в MIT-репозиторий; материал этого скилла — оригинальный,
> по datasheet и спецификациям.

Имена API и опции LUFA/Arduino core зависят от версии — сверять с документацией
выбранной версии, а не полагаться на примеры из интернета.

## 5. Сравнение с V-USB на ATmega328PB

| Критерий | ATmega32U4 (native USB) | ATmega328PB + V-USB |
|---|---|---|
| Скорость | USB 2.0 full-speed, 12 Мбит/с | USB 1.1 low-speed, 1.5 Мбит/с |
| Контроллер | Аппаратный: DPRAM 1 КБ, EP0 + EP1..EP6 | Программный bit-bang на GPIO (D+ PD2/INT0, D− PD4) |
| Типы передач | control, interrupt, bulk, isochronous (по datasheet) | Только control и interrupt |
| `wMaxPacketSize` interrupt | до 64 байт (FS) | ≤ 8 байт (low-speed) |
| `bInterval` interrupt | 1–255 мс (FS; типично 1–10) | обычно 10–255 мс (low-speed) |
| Обвязка | Не требует стабилитронов/pull-up на D−; нужен кварц для PLL (и `UCAP`/LDO по схеме) | Pull-up 1.5 кОм на D−, стабилитроны 3.6 В, кварц 16 МГц, доработка платы |
| Прошивка | USB-загрузчик (Caterina и др.) или ISP/ICSP; `avrdude -c avr109` | UART-загрузчик через USB-UART мост или ISP; V-USB в загрузчике не активен |
| Тайминги | Аппаратный USB-контроллер, PLL 48 МГц | Критичны; `usbPoll()` часто, без длинных ISR/`delay()` |
| Подходит для | Полноценный HID, составные устройства, CDC ACM, большие отчёты | Простые HID-отчёты (клавиатура/мышь), когда плата уже есть |

Подробнее про V-USB, ATmega328PB и USB-UART мост — в
[`arduino-nano-v3.md`](arduino-nano-v3.md).

## 6. Дескрипторы HID для ATmega32U4

| Дескриптор | Поле | Значение / комментарий |
|---|---|---|
| Device | `bLength` | `18` (`0x12`) |
| Device | `bDescriptorType` | `0x01` |
| Device | `bcdUSB` | `0x0200` (USB 2.0; байты `00 02`) |
| Device | `bDeviceClass` | `0` (класс на интерфейсе) |
| Device | `bMaxPacketSize0` | `8/16/32/64` — зависит от стека и загрузчика; сверить с EP0 |
| Device | `idVendor` / `idProduct` | Собственный/разрешённый VID/PID; типовые платы — см. §3 |
| Device | `bcdDevice` | Версия устройства, например `0x0100` |
| Device | `bNumConfigurations` | `1` |
| Config | `wTotalLength` | `9 + 9 + 9 + 7 = 34` (`0x22`) для одного interrupt IN |
| Config | `bmAttributes` | `0x80` (bus-powered) или `0xA0` (remote wakeup); self-powered — `0xC0` |
| Config | `bMaxPower` | По реальному току, единицы 2 мА (например, `0x32` = 100 мА) |
| Interface | `bInterfaceClass` | `0x03` (HID) |
| Interface | `bInterfaceSubClass` | `1` (boot) или `0` (non-boot) |
| Interface | `bInterfaceProtocol` | `1` (keyboard), `2` (mouse), `0` (non-boot) |
| HID `0x21` | `bcdHID` | `0x0111` (байты `11 01`) |
| HID `0x21` | `bNumDescriptors` | `1` |
| HID `0x21` | тип / длина | `0x22` (report), `wDescriptorLength` = фактическая длина |
| Endpoint | `bEndpointAddress` | `0x81` (IN); при необходимости OUT — `0x02` и т.п. |
| Endpoint | `bmAttributes` | `0x03` (interrupt) |
| Endpoint | `wMaxPacketSize` | `1..64` (FS); для boot-клавиатуры достаточно `8`; можно `64` |
| Endpoint | `bInterval` | `1..255` мс (FS), типично `1..10` мс |

Особенности:

- Boot-устройство (`bInterfaceSubClass=1`) обязано поддерживать
  `GET_PROTOCOL`/`SET_PROTOCOL`; для non-boot (`SubClass=0`) STALL на эти
  запросы допустим.
- Boot-клавиатура: 8-байтный input-отчёт (modifiers, reserved, 6 keycodes) и
  1-байтный output (5 LED + 3 padding). Boot-мышь: 3 байта input (+ колесо — 4).
- Report ID: если используется, добавляется первым байтом каждого отчёта и
  учитывается в `wMaxPacketSize`.
- `bMaxPacketSize0` зависит от стека/загрузчика: у LUFA/Arduino core и
  загрузчиков встречаются разные значения; сверять с фактической EP0 и
  `lsusb -v`.

Полезные файлы скилла:

- [`../assets/atmega32u4-descriptors.h`](../assets/atmega32u4-descriptors.h) —
  оригинальные дескрипторы boot-клавиатуры для ATmega32U4 (device/config/HID/
  endpoint/strings/report + таблица `usb_descriptor_set_t`);
- [`../assets/atmega32u4-usb-config.h`](../assets/atmega32u4-usb-config.h) —
  константы размеров EP, битов регистров, VID/PID TODO, PLL;
- [`../assets/descriptors-keyboard.c`](../assets/descriptors-keyboard.c) —
  нейтральный шаблон дескрипторов boot-клавиатуры;
- [`../assets/hid-common.h`](../assets/hid-common.h) — именованные константы HID;
- [`../assets/report-descriptor-keyboard.hex`](../assets/report-descriptor-keyboard.hex) —
  hex report descriptor (63 байта), совпадает с массивом в `atmega32u4-descriptors.h`;
- [`hid-descriptors.md`](hid-descriptors.md), [`report-descriptor.md`](report-descriptor.md),
  [`hid-requests.md`](hid-requests.md) — теория и примеры;
- [`../scripts/check-hid-descriptor.sh`](../scripts/check-hid-descriptor.sh),
  [`../scripts/decode-report-descriptor.sh`](../scripts/decode-report-descriptor.sh) —
  проверка и разбор дескрипторов.

## 7. Endpoint'ы, DPRAM и регистры ATmega32U4

У ATmega32U4 встроенный USB-контроллер с DPRAM 1 КБ и семью endpoint'ами:
EP0 (control) и EP1..EP6 (программируемые). Не путать с AT90USB — другой набор
регистров/возможностей; сверять datasheet ATmega32U4.

| Регистр | Назначение | Биты/флаги (сверить datasheet) |
|---|---|---|
| `UHWCON` | Управление USB-площадкой | `UVREGE` — включение внутреннего USB-регулятора 3,3 В |
| `USBCON` | Управление USB-контроллером | `USBE` — включить; `FRZCLK` — заморозить тактирование USB; `OTGPADE` — питание OTG/USB-площадки |
| `USBSTA` | Статус USB | `VBUS` — наличие VBUS; `SPEED` — скорость (чтение) |
| `PLLCSR` | PLL 48 МГц | `PINDIV` — предделитель (16 МГц → /2); `PLLE` — включить PLL; `PLOCK` — захват PLL (чтение) |
| `UDCON` | Подключение к шине | `DETACH` — 1 = отключено, 0 = подключено (attach) |
| `UDIEN` / `UDINT` | Прерывания USB general | Разрешение/флаги (reset, suspend, resume, SOF и др.) |
| `UDADDR` | Адрес устройства | `UADD[6:0]` — адрес; `ADDEN` — применить адрес (в `iom32u4.h` именно `UDADDR`, не `UADDR`) |
| `UENUM` | Выбор endpoint'а | Номер EP (0..6) для доступа к `UECONX`/`UECFG*`/`UEINTX`/`UEDATX` |
| `UECONX` | Управление выбранной EP | Включение EP, сброс, тип передачи |
| `UECFG0X` | Конфигурация EP | Тип передачи, направление |
| `UECFG1X` | Конфигурация EP | Размер буфера (`EPSIZE`), число банков, выделение DPRAM |
| `UEINTX` | Флаги выбранной EP | `RXSTPI`, `RXOUTI`, `TXINI`, `FIFOCON`, `RWAL`, `NAKINI` и др. |
| `UEDATX` | Данные выбранной EP | Чтение/запись FIFO |
| `UEINT` / `UEIENX` | Прерывания EP | Флаг/разрешение прерывания выбранной EP |

Кодирование размера endpoint'а в `UECFG1X` (`EPSIZE`, поле 6:4 — сверить с
datasheet ATmega32U4):

| `EPSIZE[2:0]` | Размер буфера | Комментарий |
|---|---|---|
| `000` | 8 байт | |
| `001` | 16 байт | |
| `010` | 32 байта | |
| `011` | 64 байта | Типичный максимум для HID FS |
| `100` | 128 байт | Допустимость для ATmega32U4 сверить с datasheet/DPRAM |
| `101` | 256 байт | Допустимость для ATmega32U4 сверить с datasheet/DPRAM; не путать с AT90USB |
| `110`, `111` | зарезервировано | |

> Точные максимальные размеры endpoint'ов и распределение DPRAM 1 КБ зависят от
> конфигурации; перед использованием 128/256 байт проверить datasheet ATmega32U4
> и выбранный стек.

Флаги `UEINTX` (по datasheet; имена/назначение сверить):

| Флаг | Назначение |
|---|---|
| `RXSTPI` | Принят SETUP-пакет (EP0) |
| `RXOUTI` | Принят OUT-пакет данных |
| `TXINI` | Готовность IN-буфера к передаче |
| `FIFOCON` | Управление FIFO (сброс/подтверждение) |
| `RWAL` | Есть место/данные в FIFO (read/write allowed) |
| `NAKINI` | Управление NAK для IN-транзакций |

Векторы прерываний USB:

| Вектор | № | Что обрабатывает | Флаги/разрешение |
|---|---|---|---|
| `USB_GEN_vect` | 10 | Общие события USB: reset, suspend, resume, SOF, VBUS и др. | `UDINT`/`UDIEN` (`EORSTI`/`EORSTE`, `SUSPI`/`SUSPE`, `WAKEUPI`/`WAKEUPE`, `SOFI`/`SOFE`) |
| `USB_COM_vect` | 11 | События endpoint'ов (EP0/EP1/EP2/EPx) | `UEINTX`/`UEINT`/`UEIENX` (`RXSTPI`, `RXOUTI`, `TXINI`, `FIFOCON`, `RWAL`, ...) |

Типовой порядок инициализации (сверить с выбранным стеком):

0. **Отключение Watchdog в секции `.init3`** (критично для Caterina!):
   Загрузчик Caterina оставляет WDT включенным (~15 мс). Функция в `.init3`
   (`MCUSR = 0; wdt_disable();`) гарантирует отключение до любых задержек
   в `main()`, иначе MCU уйдет в циклический ребут и не обнаружится хостом.
1. `UHWCON |= (1 << UVREGE);` — включить внутренний стабилизатор 3.3 В для USB PHY.
   Выдержать паузу стабилизации ~2 мс (`_delay_ms(2)`).
2. `USBCON = (1 << USBE) | (1 << FRZCLK) | (1 << OTGPADE);` — включить USB-контроллер,
   заморозить тактирование на время разгона PLL и включить питание OTG/USB-площадки.
3. Настройка и запуск PLL: `PLLCSR = (1 << PINDIV);` для кварца 16 МГц (или `0` для 8 МГц);
   запуск `PLLCSR |= (1 << PLLE);`.
4. Дождаться захвата PLL: опрос флага `PLLCSR & (1 << PLOCK)` с защитным счетчиком-таймаутом
   (предотвращает глухое зависание при сбое тактирования).
5. Снять заморозку тактирования USB: `USBCON &= ~(1 << FRZCLK);`.
6. Настроить EP0 (Control, 64 байта, single bank) и разрешить необходимые прерывания.
7. Программное подключение к шине (Attach): выставить `UDCON |= (1 << DETACH);`, выдержать
   короткую паузу (~10 мс) для чистого сброса состояния хостом, затем `UDCON = 0;` (сброс `DETACH`),
   после чего хост выполняет bus reset и начинает enumeration.

`_delay_*` допустимы только на этапе инициализации до `sei()` (см. §7.1).

### 7.1. Заголовочные файлы USB-стека (avr-libc)

Прошивка ATmega32U4 и собственный регистровый USB-стек используют четыре
AVR-специфичных заголовка avr-libc (для `avr-gcc -mmcu=atmega32u4`; при
сборке Clang с AVR-целью — совместимые заголовки avr-libc). Имена регистров,
бит и векторов ниже сверены с `avr/iom32u4.h` (avr-libc 2.0.0) и datasheet
ATmega32U4; перед сборкой сверить с установленной версией avr-libc и
datasheet/errata.

| Заголовок | Назначение в контексте ATmega32U4 | Где подключать |
|---|---|---|
| `<avr/io.h>` | Регистры и биты USB-периферии (`UHWCON`, `USBCON`, `USBSTA`, `PLLCSR`, `UDCON`, `UDINT`/`UDIEN`, `UENUM`, `UECONX`, `UECFG0X`/`UECFG1X`, `UEINTX`, `UEINT`/`UEIENX`, `UEDATX`, `UDADDR`), `_BV()` | `usb_core.c`, `usb_ep0.c`, `main.c`, заголовки с регистровыми интерфейсами |
| `<avr/wdt.h>` | Раннее отключение Watchdog через `wdt_disable()` в секции `.init3` (защита от циклического ребута Caterina) | `main.c` / файл инициализации |
| `<util/delay.h>` | `_delay_ms()`/`_delay_us()` по `F_CPU`: пауза стабилизации USB-регулятора, тайминги detach/attach | только AVR-инициализация (`usb_core.c`, `main.c`) до `sei()` |
| `<avr/interrupt.h>` | `ISR(USB_GEN_vect)`, `ISR(USB_COM_vect)`, `sei()`/`cli()`, критические секции | `usb_core.c` (ISR), `main.c` |
| `<avr/pgmspace.h>` | `PROGMEM` для дескрипторов/строк во flash; `pgm_read_byte()`/`pgm_read_word()`/`memcpy_P()` | `descriptors.c/.h`, `usb_ep0.c` |

#### `<avr/io.h>` — регистры USB-периферии

`<avr/io.h>` по `-mmcu=atmega32u4` подключает `avr/iom32u4.h` и
`avr/sfr_defs.h`: имена регистров/бит и макрос `_BV(bit)` (а также
`bit_is_set()`, `bit_is_clear()`, `loop_until_bit_is_set()` и др.).

| Регистр | Биты (имена из `iom32u4.h`) | Назначение |
|---|---|---|
| `UHWCON` | `UVREGE` | Включение внутреннего USB-регулятора 3,3 В |
| `USBCON` | `USBE`, `FRZCLK`, `OTGPADE`, `VBUSTE` | Включение USB-контроллера, заморозка тактирования USB, питание площадки |
| `USBSTA` | `VBUS`, `SPEED` | Состояние VBUS и скорости (чтение) |
| `PLLCSR` | `PINDIV`, `PLLE`, `PLOCK` | PLL 48 МГц: предделитель, включение, захват |
| `UDCON` | `DETACH`, `RMWKUP`, `LSM`, `RSTCPU` | Detach/attach, remote wakeup, low-speed, сброс CPU |
| `UDINT` / `UDIEN` | `EORSTI`/`EORSTE`, `SUSPI`/`SUSPE`, `WAKEUPI`/`WAKEUPE`, `SOFI`/`SOFE`, `EORSMI`/`EORSME`, `UPRSMI`/`UPRSME` | Флаги/разрешение общих USB-прерываний |
| `UENUM` | `UENUM_0`..`UENUM_2` | Выбор endpoint'а 0..6 для доступа к `UECONX`/`UECFG*`/`UEINTX`/`UEDATX` |
| `UECONX` | `EPEN`, `RSTDT`, `STALLRQ`, `STALLRQC` | Включение/сброс/stall выбранного endpoint'а |
| `UECFG0X` | `EPDIR`, `EPTYPE0`, `EPTYPE1` | Направление и тип передачи endpoint'а |
| `UECFG1X` | `EPSIZE0`..`EPSIZE2`, `EPBK0`/`EPBK1`, `ALLOC` | Размер буфера, число банков, выделение DPRAM |
| `UEINTX` | `RXSTPI`, `RXOUTI`, `TXINI`, `FIFOCON`, `RWAL`, `NAKINI`, `NAKOUTI`, `STALLEDI` | Флаги выбранного endpoint'а |
| `UEINT` / `UEIENX` | `EPINT0`..`EPINT6` / `RXSTPE`, `RXOUTE`, `TXINE`, `NAKINE`, `FLERRE`, `STALLEDE`, `NAKOUTE` | Флаги/разрешение прерываний endpoint'ов |
| `UEDATX` | `DAT0`..`DAT7` | Данные FIFO выбранного endpoint'а |
| `UDADDR` | `UADD0`..`UADD6`, `ADDEN` | Адрес устройства и его применение |

Важно:

- В `iom32u4.h` регистр адреса устройства называется **`UDADDR`**, а не
  `UADDR`; биты — `UADD0`..`UADD6` и `ADDEN`.
- Номера бит не хардкодить: использовать имена из `<avr/io.h>` и `_BV()`;
  например, `USBCON.FRZCLK` — бит 5 (сверить `iom32u4.h`/datasheet), а не
  произвольное значение. Если в проекте есть собственные константы бит,
  проверять их на этапе компиляции (`_Static_assert`/`static_assert`)
  против `_BV(...)` из `<avr/io.h>`.
- `UECONX`/`UECFG*`/`UEINTX`/`UEDATX` относятся к endpoint'у, выбранному
  через `UENUM`; менять `UENUM` в критических секциях с учётом прерываний
  (`cli()`/`sei()`). `UDADDR` — регистр уровня устройства (адрес USB),
  от `UENUM` не зависит.

#### `<util/delay.h>` — задержки на этапе инициализации

- `_delay_ms()`/`_delay_us()` — busy-wait по `F_CPU`; аргумент должен быть
  константой времени компиляции, оптимизация включена (`-Os`/`-O2`). Без
  `F_CPU` avr-libc предупреждает и подставляет 1 МГц; при отключённой
  оптимизации — предупреждение и неверные задержки.
- `F_CPU` задаётся под кварц: 16 МГц — `-DF_CPU=16000000UL` (с `PINDIV`),
  8 МГц (Pro Micro 3.3V) — `-DF_CPU=8000000UL`. Заголовок с `F_CPU`
  (`atmega32u4-usb-config.h` или `-DF_CPU=...`) подключать **до**
  `<util/delay.h>`.
- Применение: пауза стабилизации внутреннего USB-регулятора после
  `UHWCON |= UVREGE` (например, `_delay_ms(1)`; точное время сверить с
  datasheet/errata), тайминги detach/attach через `UDCON`, короткие паузы
  инициализации. Допустимо только до `sei()`.
- Не использовать в `USB_GEN_vect`/`USB_COM_vect` и в главном цикле:
  блокирующая задержка задерживает обслуживание USB-прерываний/endpoint'ов
  и обмен отчётами. Таймауты ожидания `PLOCK`, `RWAL`, `TXINI` и т.п. —
  ограниченный цикл/счётчик (как в примере `atmega32u4-hid-example.c`), а
  не `_delay_ms()`.

#### `<avr/interrupt.h>` — прерывания и критические секции

- `ISR(USB_GEN_vect)` — общие события USB (вектор 10 в `iom32u4.h`):
  сброс шины (`EORSTI`), suspend (`SUSPI`), resume/wakeup (`WAKEUPI`),
  SOF (`SOFI`) и др. Флаги — `UDINT`, разрешение — `UDIEN` (`EORSTE`,
  `SUSPE`, `WAKEUPE`, `SOFE`, ...).
- `ISR(USB_COM_vect)` — события endpoint'ов (вектор 11): EP0/EP1/EP2 и
  другие; номер endpoint'а — по `UEINT` (`EPINT0`..`EPINT6`), флаги —
  `UEINTX` (`RXSTPI`, `RXOUTI`, `TXINI`, `FIFOCON`, `RWAL`, ...),
  разрешение — `UEIENX` (`RXSTPE`, `RXOUTE`, `TXINE`, ...).
- Имена векторов сверять с `avr/iom32u4.h` и datasheet (раздел
  Interrupts); не использовать числовые номера векторов и устаревший
  `SIGNAL()`.
- `sei()`/`cli()` управляют глобальным флагом прерываний. Типовой порядок:
  `cli()` на время настройки USB/PLL/endpoint'ов, `sei()` после разрешения
  конкретных источников (`UDIEN`/`UEIENX`) и инициализации стека. Для
  коротких критических секций вокруг общих данных (буферы отчётов,
  кольцевой буфер) сохранять/восстанавливать `SREG`:
  ```c
  uint8_t sreg = SREG;
  cli();
  /* критическая секция */
  SREG = sreg;
  ```
  (`SREG` определён в `<avr/io.h>`, поэтому подключать оба заголовка.)
- Обработчики `ISR()` — короткие: прочитать/сбросить флаги, перенести
  данные между `UEDATX` и буфером, выставить флаг для главного цикла.
  Без `_delay_ms()`/`_delay_us()`, длинных циклов и тяжёлой логики;
  сброс флагов — по правилам `UDINT`/`UEINTX` из datasheet.

#### `<avr/pgmspace.h>` — дескрипторы и строки во flash

- ATmega32U4 — Harvard-архитектура: 32 КБ flash и 2,5 КБ SRAM. Константы
  (device/config/interface/HID/endpoint/string/report descriptors,
  UTF-16LE строки) размещать во flash через `PROGMEM`; иначе `const`-массивы
  на AVR занимают SRAM (`.rodata`/`data`), которой мало.
- Чтение из flash: `pgm_read_byte()`, `pgm_read_word()`, `pgm_read_dword()`,
  `memcpy_P()` (а также `strlen_P()`/`strcmp_P()` для строк). Для 16-битных
  полей дескрипторов (`wTotalLength`, `wDescriptorLength`, `wMaxPacketSize`)
  `pgm_read_word()` читает little-endian, как в USB-дескрипторах.
- Прямое разыменование `PROGMEM`-указателя на AVR недопустимо:
  `desc[i]` или `*(const uint8_t *)desc` прочитает SRAM по тому же адресу и
  вернёт неверные данные. Использовать `pgm_read_byte(&desc[i])` или
  `memcpy_P(buf, desc, len)`.
- При отдаче дескриптора через EP0 копировать байты из flash в `UEDATX`
  (или в небольшой SRAM-буфер через `memcpy_P()`), а не передавать
  flash-указатель в `memcpy()`/`memcmp()`.
- ATmega32U4 имеет 32 КБ flash (<64 КБ), поэтому достаточно near-функций
  `pgm_read_byte()`/`memcpy_P()`; far-варианты `_PF` не нужны.
- Контроль памяти: `avr-size firmware.elf` — `text` (flash) и
  `data + bss` (SRAM) должны помещаться в 32 КБ (с учётом загрузчика) и
  2,5 КБ соответственно.
- Пример:
  ```c
  static const uint8_t report_desc[] PROGMEM = { /* ... */ };
  uint8_t b = pgm_read_byte(&report_desc[0]);
  uint16_t w = pgm_read_word(&config_desc[offset]);
  uint8_t buf[8];
  memcpy_P(buf, report_desc, sizeof(buf));
  ```

#### Ограничения и переносимость

- Все четыре заголовка — AVR-специфичные (avr-libc). Подключать их только
  в AVR-исходниках прошивки; host-утилиты (`hidraw-example.c`,
  `libusb-hid-example.c`) и переносимые модули (`ring_buffer.[ch]` и т.п.)
  собираются обычным компилятором без avr-libc — только `<stdint.h>`,
  `<stdbool.h>` и стандартная библиотека C.
- Не хардкодить адреса/биты регистров и номера векторов: использовать
  имена из `<avr/io.h>`/`<avr/interrupt.h>` и `_BV()`, сверяя с
  установленной avr-libc и datasheet/errata ATmega32U4.
- `_delay_ms()`/`_delay_us()` — только на инициализации до `sei()`, не в
  `ISR()` и не в главном цикле; таймауты ожидания флагов — счётчиком.
- Дескрипторы/строки в `PROGMEM` читать только через `pgm_read_*()`/
  `memcpy_P()`; прямое разыменование на AVR даёт неверные данные.
- `F_CPU` должен соответствовать кварцу (16 МГц / 8 МГц) и быть определён
  до `<util/delay.h>`; иначе тайминги PLL/detach/attach неверны.
- Заголовок `atmega32u4-descriptors.h` с `PROGMEM` — AVR-специфичный;
  для host-проверок использовать `hid-common.h`/`descriptors-keyboard.c`
  или отдельные переносимые копии.

Источники: datasheet ATmega32U4 (Microchip) — разделы Memory (Flash/SRAM),
PLL, USB controller, Interrupts; errata ATmega32U4; документация avr-libc
(`<avr/io.h>`, `<util/delay.h>`, `<avr/interrupt.h>`, `<avr/pgmspace.h>`,
`avr/iom32u4.h`); USB 2.0/3.x и USB HID 1.11/1.12 — формат дескрипторов,
хранимых во flash.

## 8. Тактирование, PLL, fuse/lock и загрузчик

| Параметр | 16 МГц (Leonardo, Micro, Pro Micro 5V, Teensy 2.0) | 8 МГц (Pro Micro 3.3V) |
|---|---|---|
| `F_CPU` | `16000000UL` | `8000000UL` |
| Кварц | Внешний 16 МГц | Внешний 8 МГц |
| PLL | 48 МГц от 16 МГц через предделитель | 48 МГц от 8 МГц без предделителя |
| `PLLCSR.PINDIV` | Включён (деление на 2) | Выключен (сверить datasheet/LUFA) |
| `UHWCON.UVREGE` | По схеме (внутренний регулятор 3,3 В) | По схеме; часто внешний LDO/питание 3,3 В |
| `USBCON` | `USBE`, `FRZCLK`, `OTGPADE` — по datasheet/стеку | То же, сверить с выбранным стеком |

Важные регистры:

- `UHWCON.UVREGE` — включает внутренний USB-регулятор 3,3 В; если на плате
  внешний LDO, следовать схеме и выбранному стеку.
- `USBCON.USBE` — включение USB-контроллера; `USBCON.FRZCLK` — заморозка
  тактирования USB (снимается после `PLOCK`); `USBCON.OTGPADE` — питание
  OTG/USB-площадки (сверить с datasheet).
- `PLLCSR` (`PINDIV`, `PLLE`, `PLOCK`) — настройка PLL 48 МГц; при 8 МГц
  настройка иная — сверять datasheet §PLL и документацию LUFA/Arduino core.
- `UDCON` (`DETACH`) — программный detach/attach; после attach хост делает
  bus reset и enumeration.
- `CLKPR` — предделитель тактирования MCU, **не fuse**. В некоторых
  сторонних примерах его ошибочно называют «записью fuse»; это неверно.

Fuse/lock:

| Параметр | Что делать |
|---|---|
| Конкретные байты | **Не приводить без проверки** datasheet ATmega32U4 и выбранного загрузчика/платы |
| Сначала сохранить | Прочитать и сохранить текущие fuse/lock: `avrdude -p m32u4 -U lfuse:r:-:h -U hfuse:r:-:h -U efuse:r:-:h -U lock:r:-:h` |
| Запись fuse | Только с явным подтверждением пользователя; ошибка может заблокировать чип |
| `BOOTRST`/`BOOTSZ`/`HWBE` | Зависят от платы и загрузчика (Caterina, Teensy и др.); сверять схему и документацию |
| Загрузчик | У Leonardo/Pro Micro — Caterina (двойной сброс, окно около 8 с); у клонов может быть DFU/собственный |

Caterina (Leonardo/Pro Micro):

- вход в загрузчик — **двойной сброс** (короткое нажатие RESET дважды);
- окно загрузчика — около 8 секунд (точное окно сверить с документацией
  Arduino/Caterina);
- после сброса устройство появляется как CDC ACM (`/dev/ttyACM*`), а не как HID;
- прошивка: `avrdude -c avr109 -p m32u4 -P /dev/ttyACM* -U flash:w:file.hex:i`
  (порт и имя файла подставить свои; запускать только с подтверждением);
- **Грабля с Watchdog**: Caterina передаёт управление приложению с включённым сторожевым
  таймером WDT на ~15 мс. В `main()` без раннего отключения прошивка не успевает
  пройти инициализацию и задержки `_delay_ms()`. Обязательно в коде прошивки:
  ```c
  #include <avr/wdt.h>
  void wdt_init(void) __attribute__((naked)) __attribute__((section(".init3")));
  void wdt_init(void) {
      MCUSR = 0;
      wdt_disable();
  }
  ```
  Это гарантирует снятие WDT до инициализации C-рантайма и входа в `main()`.
- VID/PID загрузчика отличаются от VID/PID скетча и зависят от платы/ревизии —
  проверять `lsusb -v`; у клонов Pro Micro загрузчик может отличаться
  (DFU, собственный), тогда команда/способ входа другие;
- при 8 МГц PLL настраивается иначе — сверять datasheet и выбранный стек.

Правила безопасности:

- не выполнять erase/DFU/запись flash или fuse без явного подтверждения;
- перед изменениями сохранить текущие fuse/lock и VID/PID;
- не утверждать, что загрузчик клона совпадает с Caterina без проверки.

## 9. USB-подключение (Micro-USB / Type-C)

| Сигнал | Назначение | Примечание |
|---|---|---|
| VBUS | 5 В от хоста | Bus-powered или self-powered; `bMaxPower` по реальному току |
| GND | Земля | Общий с хостом |
| D+ / D− | Дифференциальная пара USB | У ATmega32U4 — встроенный трансивер; полярность и разводку проверить по схеме |
| CC1 / CC2 (Type-C) | Конфигурация подключения | **Обязательны pull-down 5.1 кОм** на CC1 и CC2 для подачи VBUS/данных |
| 3,3 В LDO / `UCAP` | Питание USB-площадки/регулятора | Внутренний `UVREGE` или внешний LDO; `UCAP` — по datasheet/схеме |
| ESD / последовательные резисторы | Защита/согласование | По схеме платы; не игнорировать |

Предупреждения:

- **Не подавать 5 В на D+/D−** — уровни USB-линий 3,3 В; проверить защиту и
  разводку.
- **Type-C**: без CC pull-down 5.1 кОм на CC1/CC2 хост может не подать VBUS и
  данные; проверить разводку D+/D− и наличие 3,3 В LDO.
- **Платы с зарядкой** (TP4056-подобные): проверить совместную работу зарядки и
  USB-данных, обратное питание и переключатели питания; не подавать питание
  одновременно с двух источников без анализа схемы.
- **Bus-powered / self-powered**: корректно указать `bmAttributes` и `bMaxPower`;
  при self-powered — не питать USB-тракт от шины без необходимости.
- **ESD/защита**: смотреть схему конкретной платы; у клонов защита может
  отсутствовать.

## 10. Прошивка и отладка

| Задача | Инструмент/команда | Комментарий |
|---|---|---|
| Компиляция | `avr-gcc -mmcu=atmega32u4 -DF_CPU=16000000UL ...` | Для 8 МГц — `F_CPU=8000000UL`; Clang/LLVM с AVR-целью или avr-gcc |
| Прошивка через загрузчик | `avrdude -c avr109 -p m32u4 -P /dev/ttyACM* -U flash:w:file.hex:i` | Caterina; запускать только с подтверждением; порт проверить |
| ISP/ICSP | `avrdude -c <programmer> -p m32u4 ...` | Распиновку MOSI/MISO/SCK/RESET сверить с datasheet ATmega32U4 и схемой платы |
| DFU (если есть) | `dfu-programmer`/`dfu-util` | Не запускать без подтверждения; зависит от загрузчика |
| JTAG | Аппаратный отладчик | Выводы JTAG сверить с datasheet и схемой; у части плат не выведен |
| Дескрипторы | `lsusb -v -d VID:PID` | `bcdUSB 0x0200`, `bMaxPacketSize0`, HID `0x21`, endpoint'ы |
| Ядро | `dmesg \| grep -iE 'usb\|hid\|usbhid'` | Ожидаем `new full-speed USB device`, `hid-generic`, `input`, `hidraw` |
| hidraw | `/dev/hidrawN`, `udevadm info` | Права через udev-правила |
| Шина | `usbmon`, Wireshark | Может требовать root/debugfs |
| HID-утилиты | `hid-recorder`, `hid-decode`, `usbhid-dump` | Чтение отчётов и разбор report descriptor |

Пример сборки (только сборка; прошивка — только с явного подтверждения
пользователя; `-Os`/`-O2` обязательны для `_delay_ms()`/`_delay_us()`):

```bash
avr-gcc -mmcu=atmega32u4 -DF_CPU=16000000UL -Os -Wall -Wextra \
    -o firmware.elf main.c
avr-size firmware.elf   # text (flash) / data+bss (SRAM, 2,5 КБ)
avr-objcopy -O ihex firmware.elf firmware.hex
# Прошивка — только после подтверждения и проверки порта/загрузчика:
# avrdude -c avr109 -p m32u4 -P /dev/ttyACM0 -U flash:w:firmware.hex:i
```

Скрипт диагностики: [`../scripts/check-atmega32u4-hid.sh`](../scripts/check-atmega32u4-hid.sh).

## 11. Диагностика на Linux

ATmega32U4 имеет **native USB 2.0 full-speed**: HID-интерфейс имеет
`bInterfaceClass=03`, а скорость в sysfs — `speed=12`. Это отличается от:

- **V-USB / ATmega328PB** — low-speed `speed=1.5`, `bcdUSB 1.10`,
  `wMaxPacketSize ≤ 8`;
- **USB-UART моста** (CH340/FT232/CP210x/PL2303) — vendor-specific класс,
  драйверы `ch341`/`ftdi_sio`/`cp210x`/`pl2303`, `/dev/ttyUSB*`, не HID.

Базовые команды:

```bash
lsusb
lsusb -d VID:PID -v
lsusb -t
cat /sys/bus/usb/devices/*/speed            # 12 = full-speed, 1.5 = low-speed
cat /sys/bus/usb/devices/*/idVendor
cat /sys/bus/usb/devices/*/idProduct
ls -l /dev/hidraw*
udevadm info --query=all --name=/dev/hidraw0
dmesg | grep -iE 'usb|hid|usbhid|full-speed|low-speed|caterina|cdc_acm|ttyACM|hidraw'
```

Ожидаемые признаки ATmega32U4 HID:

- `lsusb -v`: `bcdUSB 2.00` (`0x0200`), `bMaxPacketSize0` (8/16/32/64),
  `bInterfaceClass 3 Human Interface Device`, HID descriptor `0x21`,
  `wMaxPacketSize` ≤ 64, `bInterval` 1–255 (типично 1–10);
- `/sys/bus/usb/devices/.../speed` = `12`;
- `dmesg`: `new full-speed USB device`, `hid-generic`, `input`, `hidraw`;
- `/dev/hidrawN` создан, `usbhid` привязан;
- при Caterina в режиме загрузчика — CDC ACM `/dev/ttyACM*` (не HID).

> `dmesg` и `usbmon` могут требовать root; для `hidraw` нужны udev-правила
> (`TAG+="uaccess"` предпочтительно или `MODE`/`GROUP`), см. [`linux-host.md`](linux-host.md).
> Изменения конфигурации хоста (udev-правила, загрузка модуля `usbmon`,
> монтирование `debugfs`) требуют прав root и выполняются только с явного
> подтверждения пользователя.

Скрипты скилла:

- [`../scripts/check-atmega32u4-hid.sh`](../scripts/check-atmega32u4-hid.sh) —
  диагностика ATmega32U4/native FS HID на Linux (sysfs, lsusb, hidraw, tty,
  dmesg, udevadm);
- [`../scripts/hid-device-info.sh`](../scripts/hid-device-info.sh) — сведения о
  HID-устройстве по VID:PID или `/dev/hidrawN`;
- [`../scripts/parse-usbmon-hid.sh`](../scripts/parse-usbmon-hid.sh) — разбор
  HID-запросов из дампа usbmon;
- [`../scripts/check-hid-descriptor.sh`](../scripts/check-hid-descriptor.sh) —
  проверка configuration descriptor HID;
- [`../scripts/decode-report-descriptor.sh`](../scripts/decode-report-descriptor.sh) —
  разбор report descriptor.

## 12. Типовые проблемы

| Симптом | Вероятная причина | Что проверить |
|---|---|---|
| Устройство не видно в `lsusb` | Не включены `UVREGE`/`USBE`/PLL, нет attach, неверный кварц | `UHWCON.UVREGE`, `USBCON.USBE/FRZCLK`, `PLLCSR.PLLE/PINDIV/PLOCK`, `UDCON`, кварц 8/16 МГц, `F_CPU` |
| `dmesg`: `device descriptor read/64, error -71` | PLL/UVREGE/USBE/FRZCLK не настроены, неверный `bMaxPacketSize0`, неверный кварц/`F_CPU` | Последовательность PLL, `PLOCK`, снятие `FRZCLK`, кварц 8 vs 16 МГц, `bMaxPacketSize0` |
| `speed=1.5` при ожидании ATmega32U4 | Это low-speed устройство (V-USB/ATmega328PB) или USB-UART мост, не native FS | `lsusb -v`: `bcdUSB`, VID/PID; sysfs `speed`; схема платы |
| Нет `/dev/hidrawN` | `bInterfaceClass ≠ 0x03`, `usbhid` не привязан, ошибка report descriptor, нет interrupt IN | `lsusb -v`, `dmesg`, `readlink /sys/.../driver`, `hid-decode` |
| STALL на `SET_IDLE` | Запрос не реализован в прошивке | Реализовать `SET_IDLE`/`GET_IDLE` (USB HID 1.11 §7.2) |
| STALL на `GET_PROTOCOL`/`SET_PROTOCOL` | Non-boot интерфейс или запросы не реализованы | Для boot (`SubClass=1`) реализовать; для non-boot STALL допустим |
| Неверный `wMaxPacketSize` | Пакет меньше отчёта или превышает допустимое для FS | Для FS — 1..64 байт; для boot-клавиатуры достаточно 8; проверить `lsusb -v` |
| Caterina не входит в загрузчик | Не выполнен двойной сброс, окно истекло, загрузчик другой | Двойной сброс, окно около 8 с, `dmesg` (`cdc_acm`, `ttyACM`), у клона — свой загрузчик |
| `avrdude -c avr109` не находит устройство | Не тот `/dev/ttyACM*`, нет прав, устройство не в загрузчике | Проверить порт, права, войти в загрузчик; VID/PID загрузчика с оговоркой |
| Клон с другим VID/PID | Другой загрузчик/ревизия/копия | `lsusb -v`, схема, документация клона; не хардкодить типовые VID/PID |
| Конфликт `usbhid` и `libusb` | `usbhid` занимает интерфейс | `libusb_detach_kernel_driver()` до claim, вернуть после; не смешивать hidraw и libusb |
| Type-C не работает | Нет CC pull-down 5.1 кОм на CC1/CC2, неверная разводка D+/D− | Проверить CC-резисторы, D+/D−, 3,3 В LDO |
| Плата с зарядкой нестабильна | Конфликт зарядки и USB-данных, обратное питание | Проверить схему TP4056-подобной зарядки, переключатели питания |
| Неверные строки/дескрипторы | Ошибка в `wDescriptorLength`/`wTotalLength`/индексах строк | `lsusb -v`, `hid-decode`, `_Static_assert` в `atmega32u4-descriptors.h` |

Подробнее — [`debugging.md`](debugging.md) и [`linux-host.md`](linux-host.md).

## 13. Чек-лист

- [ ] Идентифицированы плата, MCU (ATmega32U4?) и кварц: 16 МГц или 8 МГц.
- [ ] Выбран стек: LUFA, Arduino USB core или собственный регистровый (не TinyUSB для AVR).
- [ ] `F_CPU` соответствует кварцу (16000000UL / 8000000UL) и определён до `<util/delay.h>`.
- [ ] AVR-исходники используют `<avr/io.h>`, `<util/delay.h>`, `<avr/interrupt.h>`,
      `<avr/pgmspace.h>`; host-утилиты и переносимые модули — без avr-libc.
- [ ] `_delay_ms()`/`_delay_us()` — только на инициализации до `sei()`; в ISR и
      главном цикле нет блокирующих задержек; таймауты `PLOCK`/`RWAL` — счётчиком.
- [ ] Дескрипторы/строки в `PROGMEM` и читаются через `pgm_read_byte()`/`memcpy_P()`;
      `avr-size` проверен (flash/SRAM); `ISR(USB_GEN_vect)`/`ISR(USB_COM_vect)` и
      `UDIEN`/`UEIENX` согласованы.
- [ ] Watchdog отключен в `.init3` (`MCUSR = 0; wdt_disable();`) для предотвращения
      циклического сброса после загрузчика Caterina.
- [ ] PLL и USB PHY настроены: `UHWCON |= (1 << UVREGE)` (пауза 2 мс),
      `USBCON = (1 << USBE) | (1 << FRZCLK) | (1 << OTGPADE)`,
      `PLLCSR` (PINDIV для 16 МГц, PLLE), ожидание `PLOCK` с таймаутом, снятие `FRZCLK`.
- [ ] `UDCON` detach/attach выполнен (`UDCON |= (1 << DETACH)` -> пауза -> `UDCON = 0`);
      после attach проходит enumeration.
- [ ] EP0 control настроена; `bMaxPacketSize0` (8/16/32/64) совпадает с EP0 и стеком.
- [ ] Дескрипторы: `bcdUSB 0x0200`, `bInterfaceClass=0x03`, HID `0x21`, report `0x22`,
      interrupt IN `0x81`, `wMaxPacketSize` 1..64, `bInterval` 1..255 (типично 1..10).
- [ ] Boot-клавиатура: 8-байтный input, 1-байтный output (LED); Report ID учтён,
      если используется.
- [ ] HID-запросы `GET_REPORT`/`SET_REPORT`/`GET_IDLE`/`SET_IDLE` обработаны;
      для boot — `GET_PROTOCOL`/`SET_PROTOCOL`.
- [ ] `wMaxPacketSize` ≤ 64 (FS), boot-отчёт 8 байт помещается.
- [ ] Проверены `lsusb -v` (`speed=12`, `bcdUSB 0x0200`, `bInterfaceClass=0x03`),
      `dmesg` (`new full-speed USB device`, `hid-generic`, `hidraw`), `/dev/hidrawN`.
- [ ] Запущен `check-atmega32u4-hid.sh`; при необходимости — `hid-recorder`, `usbmon`.
- [ ] Fuse/lock прочитаны и сохранены; запись/erase/DFU — только с подтверждением.
- [ ] Загрузчик: Caterina (двойной сброс, окно ~8 с, `/dev/ttyACM*`, `avrdude -c avr109`)
      или загрузчик клона; VID/PID загрузчика проверены.
- [ ] Type-C: CC pull-down 5.1 кОм на CC1/CC2; D+/D− и 3,3 В LDO проверены;
      5 В на D+/D− не подаётся; плата с зарядкой проверена.
- [ ] Не использовались GPL/AGPL-исходники AVR-USB-DEV; код оригинальный.

## 14. Источники

- Datasheet ATmega32U4 (Microchip) и errata ATmega32U4; официальные app notes
  Microchip/Atmel; при расхождении приоритет у datasheet/errata.
- Документация avr-libc: `<avr/io.h>`, `<util/delay.h>`, `<avr/interrupt.h>`,
  `<avr/pgmspace.h>`; заголовок `avr/iom32u4.h` (имена регистров/бит/векторов).
- Спецификации USB 2.0/3.x, USB HID 1.11/1.12, USB HID Usage Tables.
- Документация LUFA (Lightweight USB Framework for AVRs), Arduino USB core
  (`USBAPI.h`, `PluggableUSB`, `HID.h`), документация загрузчика Caterina;
  лицензии стеков проверять в их репозиториях.
- Документация ядра Linux: `Documentation/usb`, `Documentation/hid`, `hidraw`,
  `usbmon`, `usbhid`, `cdc_acm`, `usbutils`.
- Схемы Arduino Leonardo, Arduino Micro, SparkFun Pro Micro 5V/16MHz и
  3.3V/8MHz, Teensy 2.0, клонов «Pro Micro Type-C»; datasheet зарядных
  контроллеров (TP4056 и подобных) — при наличии.
- Документация libusb 1.0, hidapi, hid-tools, usbhid-dump, usbutils.
- Смежные файлы: [`arduino-nano-v3.md`](arduino-nano-v3.md),
  [`end-to-end.md`](end-to-end.md), [`firmware-mcu.md`](firmware-mcu.md),
  [`debugging.md`](debugging.md), [`linux-host.md`](linux-host.md),
  [`hid-requests.md`](hid-requests.md), [`hid-descriptors.md`](hid-descriptors.md),
  [`report-descriptor.md`](report-descriptor.md), [`../SKILL.md`](../SKILL.md).
