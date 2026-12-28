---
name: usb-hid
description: Use when working with USB HID devices end-to-end — requirements, MCU choice, HID descriptors (0x21), report descriptor, HID class requests (GET_REPORT, SET_REPORT, GET/SET_IDLE, GET/SET_PROTOCOL), HID firmware on AT89C5131/STM32/RP2040, HID enumeration, Linux hidraw/hidapi/libusb host tools, usbmon/hid-recorder debugging, or diagnosing HID device issues (descriptor errors, missing hidraw node, Permission denied, STALL/NAK, EPIPE/ETIMEDOUT, Report ID mismatch, boot vs report protocol). Also covers native USB full-speed HID on ATmega32U4 boards (Arduino Leonardo, Pro Micro 5V/16MHz and 3.3V/8MHz, Teensy 2.0), LUFA/Arduino USB stacks, Caterina bootloader, Arduino Nano v3.0 / ATmega328PB boards without native USB, V-USB low-speed HID, and USB-UART bridges (CH340/FT232/CP210x, virtual COM port / CDC ACM — not HID). Covers keyboards, mice, consumer and vendor-defined HID reports.
license: MIT
metadata:
  author: vsior
  version: 0.5.5
---

# USB HID: сквозной процесс создания и взаимодействия с устройством

Скилл описывает полный путь USB-HID устройства: требования, выбор MCU, дескрипторы,
report descriptor, прошивка, enumeration, host-часть на Linux, обмен отчётами и отладка.
Материалы разбиты на справочники в `references/`; точка входа — этот файл.

## Базовый принцип: простое устройство по умолчанию (KISS)

Если пользователь явно не запрашивает сложную структуру (составное/композитное устройство,
несколько интерфейсов, сложные составные дескрипторы, мультирепорты с Report ID), **всегда
стремиться реализовать самое простое, лаконичное и надёжное решение**:
- **Минимальный рабочий скелет HID**: 1 конфигурация, 1 интерфейс (`bInterfaceClass=0x03`),
  1-2 endpoint'а (Control EP0 + Interrupt IN, при необходимости Interrupt OUT);
- **Минимальный Report Descriptor**: фиксированный размер входных/выходных отчётов без лишних
  Report ID, если устройство передаёт единый блок данных или стандартную структуру (например,
  Generic HID на 64 байта или классический Boot Keyboard/Mouse);
- **Компактный код без оверинжиниринга**: прямой регистровый код или лаконичные функции
  без тяжелых сторонних фреймворков, избыточных абстракций и многоуровневых обёрток.

## Когда применять

- Проектирование или разбор **HID report descriptor** (Usage Page/Usage, Collection,
  Report Size/Count, Logical/Physical Min/Max, Input/Output/Feature, Report ID).
- **Дескрипторы HID-устройства**: HID descriptor `0x21`, interface с `bInterfaceClass=0x03`,
  полный configuration descriptor, `GET_DESCRIPTOR` `0x2100`/`0x2200`, строки.
- **HID class requests**: `GET_REPORT`, `SET_REPORT`, `GET_IDLE`, `SET_IDLE`,
  `GET_PROTOCOL`, `SET_PROTOCOL`; boot vs report protocol.
- **Прошивка HID на MCU**: AT89C5131, C8051F320, AT90USB, STM32, RP2040, ATmega32U4 — EP0
  state machine, interrupt IN/OUT, обработка HID-запросов.
- **ATmega32U4 / Arduino Leonardo / Pro Micro / Teensy 2.0**: native USB 2.0 full-speed HID
  (DPRAM 1 КБ, EP0 + EP1..EP6, PLL 48 МГц), стеки LUFA/Arduino USB core, PLL/fuse,
  загрузчик Caterina, дескрипторы и диагностика.
- **Платы без аппаратного USB**: Arduino Nano v3.0 / ATmega328PB — разобраться, что
  USB-UART мост не даёт HID, и выбрать V-USB (low-speed) или плату с native USB.
- **Enumeration** HID-устройства и переход к обмену отчётами.
- **Host Linux**: `lsusb -v`, `dmesg`, sysfs, `hidraw`, `hidapi`, `libusb`, `usbmon`,
  Wireshark, `hid-recorder`/`hid-decode`/`usbhid-dump`, udev-правила.
- **Отладка** HID: устройство не появилось, ошибка дескриптора, нет hidraw,
  `Permission denied`, `EPIPE`/`ETIMEDOUT`, несовпадение длины отчёта, лишний Report ID,
  STALL/NAK, неправильный `bInterval`, питание/remote wakeup.

## Когда НЕ применять

- Чистый USB-UART/CDC ACM без HID-задачи (в т.ч. мосты CH340/FT232/CP210x) — не HID;
  см. [`references/arduino-nano-v3.md`](references/arduino-nano-v3.md), будущий `usb-cdc`.
  Аппаратная доработка/пайка под V-USB — только с явным подтверждением пользователя.
- ATmega328PB/V-USB low-speed — это [`references/arduino-nano-v3.md`](references/arduino-nano-v3.md),
  а не native USB; ATmega32U4 без HID (CDC ACM, DFU, загрузчик Caterina) —
  будущие `usb-cdc`/`usb-firmware-mcu`.
- TinyUSB для AVR/ATmega32U4 — не поддерживается; для ATmega32U4 см.
  [`references/atmega32u4.md`](references/atmega32u4.md) (LUFA, Arduino USB core,
  собственный регистровый стек).
- Общие USB-дескрипторы (device/configuration/interface/string) без HID-специфики →
  будущий скилл `usb-descriptors`.
- Последовательность enumeration и стандартные запросы без HID-класса →
  будущий скилл `usb-enumeration`.
- Прошивка USB-периферии MCU вне HID-задачи (CDC, FTDI, DFU) → будущий скилл
  `usb-firmware-mcu`.
- Общая работа с USB из Linux user space вне HID (libusb/udev/usbmon для любого класса) →
  будущий скилл `usb-linux-host`.
- Протокол шины, пакеты, CRC, транзакции → будущий скилл `usb-bus-protocol`.

## Критические особенности для ATmega32U4 (Leonardo / Pro Micro / Caterina)

При реализации прошивок под ATmega32U4 (особенно на платах с загрузчиком Caterina)
строго соблюдать следующие аппаратно-программные правила:

1. **Обязательное отключение Watchdog на самом раннем этапе (секция `.init3`)**:
   Загрузчик Caterina перед передачей управления пользовательской прошивке оставляет
   Watchdog активным с минимальным таймаутом (~15 мс). Если не сбросить флаг перезагрузки
   в `MCUSR` и не отключить WDT до входа в `main()` (через функцию в секции `.init3`:
   `MCUSR = 0; wdt_disable();` из `<avr/wdt.h>`), контроллер уйдет в бесконечный цикл
   перезагрузок при любых стартовых задержках инициализации. Симптом: USB-устройство
   вообще не появляется на хосте (нет сообщений в `dmesg`, `lsusb` не видит чип).
2. **Строгая последовательность инициализации USB PHY и PLL**:
   - **Включение стабилизатора 3.3 В**: `UHWCON |= (1 << UVREGE);` и пауза ~2 мс
     на стабилизацию питания трансивера (конденсатор `UCAP`).
   - **Включение USB-контроллера и OTG-площадки**:
     `USBCON = (1 << USBE) | (1 << FRZCLK) | (1 << OTGPADE);` (заморозка `FRZCLK`
     на время настройки тактирования).
   - **Настройка и запуск PLL**: `PINDIV = 1` для кварца 16 МГц (или `0` для 8 МГц),
     запуск `PLLCSR |= (1 << PLLE);` и обязательное ожидание бита `PLOCK`
     (с защитным программным таймаутом).
   - **Снятие заморозки тактирования**: `USBCON &= ~(1 << FRZCLK);`.
   - **Программное подключение к шине (Attach)**: `UDCON = 0;` (сброс бита `DETACH`),
     при необходимости с предварительной паузой после выставления `DETACH=1` для
     гарантированного обнаружения повторного подключения хостом.

## Безопасность: изменения конфигурации хоста

Скилл описывает, какие права, udev-правила и модули нужны для работы с HID,
но **сам ничего в системе не меняет**. Скрипты в `scripts/` только читают
информацию (sysfs, `lsusb`, `udevadm info`, `dmesg`) и не загружают модули,
не пишут в sysfs и не применяют udev-правила.

Действия, меняющие постоянную конфигурацию или состояние хоста — размещение
правил в `/etc/udev/rules.d/`, добавление пользователя в группу `plugdev`,
перечитывание/применение правил udev, загрузка модуля `usbmon`, монтирование
`debugfs`, установка пакетов (`hid-tools` и т.п.) — требуют прав root и
выполняются **только с явного подтверждения пользователя**. Перед изменением
проверьте и при необходимости сохраните текущее состояние (существующие
правила, `mount`, `lsmod`, состав групп пользователя).

Предпочтительные безопасные варианты:

- для доступа к `/dev/hidrawN` — udev-правило с `TAG+="uaccess"`
  (доступ по активной локальной сессии через systemd-logind) вместо
  `MODE="0666"`; для headless/SSH — `MODE="0660", GROUP="plugdev"` только
  по согласованию с администратором;
- для отладки шины — чтение уже доступного `/sys/kernel/debug/usb/usbmon/`
  (если `debugfs` смонтирован); загрузка модуля `usbmon` и монтирование
  `debugfs` — только администратором и с подтверждения пользователя.

Справочные шаблоны правил и примеры (с предупреждениями) собраны в
[`references/linux-host.md`](references/linux-host.md) (§2.4, §5.1) и
[`assets/udev-rule-example.rules`](assets/udev-rule-example.rules).

## Маршрут end-to-end

| # | Этап | Что сделать | Reference | Критерий готовности |
|---|---|---|---|---|
| 0 | Требования | Класс, boot/report, отчёты, Report ID, питание, VID/PID | [`end-to-end.md`](references/end-to-end.md) | Понятны поля и обмен |
| 1 | Выбор MCU | USB device, 48 МГц, EP0, interrupt IN/OUT, память, программатор; если у MCU нет USB device — проверить USB-UART мост и вариант V-USB/CDC; для ATmega32U4 — native USB FS с PLL | [`end-to-end.md`](references/end-to-end.md), [`firmware-mcu.md`](references/firmware-mcu.md), [`arduino-nano-v3.md`](references/arduino-nano-v3.md), [`atmega32u4.md`](references/atmega32u4.md) | Платформа выбрана, есть datasheet |
| 2 | Инструменты | Компилятор, прошиватель, `lsusb`, `hid-tools`, `usbmon` | [`end-to-end.md`](references/end-to-end.md) | Сборка и `lsusb` работают |
| 3 | Дескрипторы | Device/Config/Interface/HID `0x21`/Endpoint/Strings | [`hid-descriptors.md`](references/hid-descriptors.md) | `wTotalLength`/`wDescriptorLength` согласованы |
| 4 | Report descriptor | Usage, Collection, поля, Report ID | [`report-descriptor.md`](references/report-descriptor.md) | `hid-decode`/`hidrd` разбирает; размеры сходятся |
| 5 | Прошивка | Тактирование, EP0, HID-запросы, interrupt EP | [`firmware-mcu.md`](references/firmware-mcu.md), [`hid-requests.md`](references/hid-requests.md) | Отвечает на стандартные и HID-запросы |
| 6 | Enumeration | Reset, address, descriptors, `SET_CONFIGURATION`, `SET_IDLE` | [`end-to-end.md`](references/end-to-end.md), [`hid-requests.md`](references/hid-requests.md) | Нет STALL на штатных запросах |
| 7 | Host Linux | `lsusb -v`, hidraw/hidapi/libusb, udev | [`linux-host.md`](references/linux-host.md) | Читается input-отчёт, hidraw создан |
| 8 | Обмен отчётами | Interrupt IN/OUT, GET/SET_REPORT, feature | [`hid-requests.md`](references/hid-requests.md), [`linux-host.md`](references/linux-host.md) | Хост читает и отправляет отчёты |
| 9 | Отладка/приёмка | `dmesg`, `usbmon`, `hid-recorder`, чек-лист | [`debugging.md`](references/debugging.md), [`end-to-end.md`](references/end-to-end.md) | Все пункты чек-листа закрыты |

## Карта скилла

### Справочники

| Файл | Когда читать/использовать |
|---|---|
| [`references/end-to-end.md`](references/end-to-end.md) | Планирование этапов, выбор MCU, критерии перехода, приёмка |
| [`references/atmega32u4.md`](references/atmega32u4.md) | ATmega32U4: native USB FS HID, Leonardo/Pro Micro/Teensy, LUFA/Arduino, PLL/fuse/Caterina, дескрипторы, заголовки avr-libc (`io`/`delay`/`interrupt`/`pgmspace`), диагностика |
| [`references/arduino-nano-v3.md`](references/arduino-nano-v3.md) | Arduino Nano v3.0/ATmega328PB: USB-UART vs V-USB, схема, fuse, HID-запросы, low-speed |
| [`references/hid-descriptors.md`](references/hid-descriptors.md) | HID descriptor `0x21`, полный configuration descriptor, hex-примеры, сверка `lsusb -v` |
| [`references/report-descriptor.md`](references/report-descriptor.md) | Item'ы, примеры клавиатуры/мыши/consumer/vendor, разбор `hid-decode` |
| [`references/hid-requests.md`](references/hid-requests.md) | Все HID class requests, boot/report, обработка в прошивке, libusb/hidraw |
| [`references/firmware-mcu.md`](references/firmware-mcu.md) | Прошивка AT89C5131, регистры, enumeration state machine, обзор MCU |
| [`references/linux-host.md`](references/linux-host.md) | `lsusb`, sysfs, hidraw/ioctl, hidapi, libusb, usbmon, hid-tools, udev, права доступа |
| [`references/debugging.md`](references/debugging.md) | Диагностика HID на Linux: симптом → причина → исправление, дампы, setup-пакеты |

### Шаблоны и примеры (`assets/`)

Файлы можно копировать в проект как основу; константы — из `hid-common.h`.

| Файл | Когда использовать |
|---|---|
| [`assets/hid-common.h`](assets/hid-common.h) | Именованные константы HID: классы/дескрипторы/запросы/Report Type/протоколы/Usage/префиксы item'ов |
| [`assets/descriptors-keyboard.c`](assets/descriptors-keyboard.c) | Полный набор дескрипторов boot-клавиатуры (device/config/HID/endpoint/strings/report) |
| [`assets/descriptors-mouse.c`](assets/descriptors-mouse.c) | Полный набор дескрипторов boot-мыши (3 кнопки + X/Y/Wheel) |
| [`assets/descriptors-vendor.c`](assets/descriptors-vendor.c) | Vendor-defined HID (`0xFF00`) с Report ID и Input/Output/Feature |
| [`assets/report-descriptor-keyboard.hex`](assets/report-descriptor-keyboard.hex) | Hex-байты report descriptor клавиатуры (совпадает с `descriptors-keyboard.c`) |
| [`assets/report-descriptor-keyboard.hex.txt`](assets/report-descriptor-keyboard.hex.txt) | Построчный разбор hex-дескриптора клавиатуры |
| [`assets/udev-rule-example.rules`](assets/udev-rule-example.rules) | Шаблон udev-правил для hidraw: `uaccess`, `SYMLINK`, `MODE/GROUP`, `usb` для libusb |
| [`assets/hidraw-example.c`](assets/hidraw-example.c) | Минимальная host-утилита Linux на hidraw: info/descriptor, read, feature ioctl |
| [`assets/libusb-hid-example.c`](assets/libusb-hid-example.c) | Минимальная утилита libusb-1.0: report descriptor, `SET_IDLE`, interrupt IN |
| [`assets/v-usb-usbconfig-nano.h`](assets/v-usb-usbconfig-nano.h) | Пример `usbconfig.h` для ATmega328PB (16 МГц, HID low-speed): пины PD2/PD4, VID/PID TODO, INT0 |
| [`assets/v-usb-hid-nano-example.c`](assets/v-usb-hid-nano-example.c) | Скелет V-USB HID (boot-клавиатура) для ATmega328PB: `usbFunctionSetup`, `usbFunctionWrite`, `usbSetInterrupt`, `usbPoll` |
| [`assets/atmega32u4-usb-config.h`](assets/atmega32u4-usb-config.h) | Константы ATmega32U4: размеры EP (EP0/64), биты `UHWCON`/`USBCON`/`PLLCSR`/`UDCON`, `F_CPU`, задержки инициализации, VID/PID TODO, PLL 16/8 МГц |
| [`assets/atmega32u4-descriptors.h`](assets/atmega32u4-descriptors.h) | Оригинальные дескрипторы boot-клавиатуры для ATmega32U4 (USB 2.0 FS, HID 0x21, report 63 байта, EP 0x81) + `usb_descriptor_set_t`; на AVR — `PROGMEM` (`pgm_read_byte()`/`memcpy_P()`) |
| [`assets/atmega32u4-hid-example.c`](assets/atmega32u4-hid-example.c) | Скелет прошивки ATmega32U4: PLL/`UVREGE`/`FRZCLK` + `_delay_ms()` на инициализации, attach/detach через `UDCON`, HID-запросы, interrupt IN 8 байт, LED через `SET_REPORT` |

### Скрипты проверки и разбора (`scripts/`)

Все скрипты — POSIX `sh` (`set -eu`), только чтение/разбор, без изменения системы.

| Скрипт | Когда использовать |
|---|---|
| [`scripts/hid-device-info.sh`](scripts/hid-device-info.sh) | Собрать сведения о HID на Linux по `VID:PID` или `/dev/hidrawN` (sysfs, lsusb, udevadm, dmesg) |
| [`scripts/decode-report-descriptor.sh`](scripts/decode-report-descriptor.sh) | Разобрать report descriptor (hex/файл): `hid-decode`/`hidrd-convert` или встроенная сводка |
| [`scripts/parse-usbmon-hid.sh`](scripts/parse-usbmon-hid.sh) | Выделить HID-запросы из дампа usbmon (0x21/0xA1, GET/SET_REPORT/IDLE/PROTOCOL, 0x2200) |
| [`scripts/check-hid-descriptor.sh`](scripts/check-hid-descriptor.sh) | Проверить configuration descriptor HID: interface 0x03, HID 0x21, report 0x22, interrupt IN, длины |
| [`scripts/check-arduino-nano-hid.sh`](scripts/check-arduino-nano-hid.sh) | Диагностика Arduino Nano v3.0/ATmega328PB на Linux: USB-UART мост vs HID/V-USB low-speed (sysfs, lsusb, hidraw, dmesg) |
| [`scripts/check-atmega32u4-hid.sh`](scripts/check-atmega32u4-hid.sh) | Диагностика ATmega32U4/native USB FS HID на Linux: `speed=12`, `bInterfaceClass=03`, `lsusb -v`, hidraw, ttyACM/ttyUSB, dmesg, udevadm |

## Порядок действий

1. **Определить ветку задачи** по входу:
   - **Только дескриптор**: этап 3–4 → [`hid-descriptors.md`](references/hid-descriptors.md),
     [`report-descriptor.md`](references/report-descriptor.md). Проверить `wDescriptorLength`,
     `wTotalLength`, сумму бит, Report ID.
   - **Прошивка**: этапы 1, 5–6 → [`firmware-mcu.md`](references/firmware-mcu.md),
     [`end-to-end.md`](references/end-to-end.md). Сверить таблицы дескрипторов и обработчики
     `SET_CONFIGURATION`/`SET_IDLE`/`GET_REPORT`.
   - **Host-утилита Linux**: этап 7–8 → [`linux-host.md`](references/linux-host.md).
     Выбрать hidraw / hidapi / libusb по таблице сравнения; описать необходимые
     udev-права (справочные примеры и предупреждения — в `linux-host.md` §2.4;
     изменения конфигурации хоста — только с подтверждения пользователя).
   - **Arduino Nano v3.0 / ATmega328PB / V-USB**: прочитать
     [`arduino-nano-v3.md`](references/arduino-nano-v3.md), запустить
     [`check-arduino-nano-hid.sh`](scripts/check-arduino-nano-hid.sh), определить
     USB-UART мост и вариант (USB-UART/CDC, V-USB или плата с native USB);
     этапы 1, 5–6.
   - **ATmega32U4 / Leonardo / Pro Micro / native USB HID**: прочитать
     [`atmega32u4.md`](references/atmega32u4.md), запустить
     [`check-atmega32u4-hid.sh`](scripts/check-atmega32u4-hid.sh), учесть native USB FS
     (PLL, `UVREGE`, загрузчик Caterina), этапы 1, 3–6.
   - **Отладка**: этап 9 → [`debugging.md`](references/debugging.md).
     Собрать `lsusb -v`, `dmesg`, `usbmon` (чтение — с правами root; см.
     `linux-host.md` §5.1), `hid-recorder`; локализовать слой.
   - **Полный цикл**: последовательно этапы 0–9 по таблице маршрута.
2. Прочитать нужный reference целиком или найти нужный раздел по заголовкам файла.
3. Для дескриптора — сверить Usage Page/Usage ID и `Report Size × Report Count = биты`.
4. Для прошивки — проверить EP0 state machine, ZLP/STALL, interrupt EP, Report ID.
5. Для host — проверить права, Report ID в буферах, отсутствие конфликта hidraw/libusb.
6. Для отладки — пройти таблицу в [`debugging.md`](references/debugging.md) и чек-лист.
7. Завершить проверкой результата ниже.

## Актуальная документация библиотек через Context7 (если доступен MCP)

Перед написанием кода под конкретную библиотеку/стек полезно сверить актуальный API
через Context7 MCP (если он подключён в клиенте; имена инструментов могут отличаться):

1. Найти библиотеку — инструмент `resolve-library-id` (например, `libusb`, `hidapi`,
   `hid-tools`, `TinyUSB`, `LUFA`, `avr-libc`, ядро Linux).
2. Запросить документацию по теме — `query-docs` с найденным ID, вопросом и версией
   (если известна); в старых клиентах инструмент может называться `get-library-docs`.
3. Использовать выдачу как подсказку по API и примерам, а не как первоисточник:
   истина — спецификации USB 2.0/3.x и HID 1.11/1.12, документация ядра Linux и
   datasheet/errata MCU; результат сверять с установленными заголовками и версией
   (`pkg-config --modversion libusb-1.0`, `hidapi`, `avr-gcc --version` и т.п.).

Если Context7 MCP недоступен или инструменты не найдены:
- можно попробовать получить документацию через `curl` к `https://context7.com`,
  но **сначала уточнить у пользователя разрешение и показать точный URL**, куда уйдёт
  запрос (именно `https://context7.com`);
- без согласия пользователя никаких сетевых запросов к Context7 не делать;
- если и это недоступно — не блокироваться: работать по первичным источникам и
  локальным заголовкам/документации.

## Проверка результата

- [ ] Report descriptor: `bLength` item'ов корректен; `Collection`/`End Collection` сбалансированы;
      суммарные биты Input/Output/Feature совпадают с буферами.
- [ ] HID descriptor `0x21`: `bcdHID`, `bNumDescriptors`, `wDescriptorLength` = фактической длине.
- [ ] Configuration: `wTotalLength` = сумме вложенных дескрипторов; `bInterfaceClass=0x03`.
- [ ] Endpoint'ы: interrupt IN (и OUT при необходимости), `wMaxPacketSize` ≥ отчёта (+ Report ID),
      `bInterval` осмыслен; boot/report protocol согласован.
- [ ] Report ID одинаково трактуется дескриптором, прошивкой и host-утилитой.
- [ ] Прошивка обрабатывает стандартные запросы и HID-запросы (или осознанно STALL);
      неизвестные запросы не вешают устройство.
- [ ] `lsusb -v -d VID:PID` показывает HID-дескриптор и endpoint'ы; `dmesg` без ошибок.
- [ ] `/dev/hidrawN` создан, права настроены (изменения udev-правил/конфигурации
      хоста — только с подтверждения пользователя); input-отчёт читается,
      feature/output работает.
- [ ] `usbmon`/`hid-recorder` подтверждают ожидаемые setup-пакеты и отсутствие лишних STALL.
- [ ] Для Arduino Nano v3.0/ATmega328PB: мост идентифицирован (CH340/FT232/CP210x — не HID),
      при V-USB — low-speed (`bcdUSB 1.10`, `bMaxPacketSize0 8`, `wMaxPacketSize ≤ 8`,
      `bInterval` low-speed), нет конфликта с мостом, `usbPoll` в цикле, HID-запросы и
      `SET_REPORT` (LED) обработаны.
- [ ] Для ATmega32U4: native USB FS (`speed=12`, `bcdUSB 0x0200`), `bInterfaceClass=0x03`,
      HID `0x21`, `wMaxPacketSize ≤ 64`, `bInterval` 1–255 (типично 1–10), `hidraw` создан;
      PLL/`UVREGE`/attach проверены, загрузчик Caterina (двойной сброс, `/dev/ttyACM*`,
      `avrdude -c avr109`) или загрузчик клона идентифицирован.
- [ ] Для ATmega32U4: Watchdog отключен в секции `.init3` (`MCUSR = 0; wdt_disable();`);
      последовательность инициализации (`UVREGE` -> пауза 2 мс -> `USBE|FRZCLK|OTGPADE` ->
      `PINDIV/PLLE` -> ожидание `PLOCK` -> снятие `FRZCLK` -> `UDCON = 0`) соблюдена.
- [ ] Для ATmega32U4: AVR-исходники используют `<avr/io.h>`, `<avr/wdt.h>`, `<util/delay.h>`,
      `<avr/interrupt.h>`, `<avr/pgmspace.h>` (host-утилиты — без avr-libc); `F_CPU`
      задан до `<util/delay.h>`; `_delay_ms()`/`_delay_us()` — только до `sei()`;
      дескрипторы в `PROGMEM` читаются через `pgm_read_byte()`/`memcpy_P()`.
- [ ] Пройден чек-лист приёмки в [`debugging.md`](references/debugging.md) / [`end-to-end.md`](references/end-to-end.md).

## Источники

- Спецификации USB 2.0/3.x; USB HID 1.11/1.12; USB HID Usage Tables.
- Документация ядра Linux: `Documentation/usb`, `Documentation/hid`, `hidraw`, `usbmon`, `usbhid`, udev/systemd.
- Документация libusb 1.0, hidapi, hid-tools, usbhid-dump, usbutils.
- Datasheet и errata конкретных MCU (AT89C5131, C8051F320/321, AT90USB, STM32, RP2040, ATmega32U4); официальные app notes MCU; TinyUSB, LUFA, HAL.
- Datasheet ATmega32U4 (Microchip), errata ATmega32U4, документация avr-libc (`<avr/io.h>`, `<util/delay.h>`, `<avr/interrupt.h>`, `<avr/pgmspace.h>`, `avr/iom32u4.h`), документация LUFA и Arduino USB core, документация Caterina, схемы Arduino Leonardo и Pro Micro 5V/16MHz, 3.3V/8MHz, Teensy 2.0.
- Datasheet ATmega328PB (Microchip), документация V-USB (Objective Development), схема Arduino Nano v3.0 конкретного производителя, datasheet CH340/FT232/CP210x.
- Datasheet/errata — приоритет при расхождении с общими описаниями.
- Context7 MCP (Upstash) — вспомогательный источник актуальной документации библиотек;
  при расхождении приоритет у спецификаций, документации ядра и datasheet/errata MCU.
