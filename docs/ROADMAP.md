# План USB-скиллов (ROADMAP)

Скиллы добавляются по мере необходимости. Каждый новый скилл живёт в `skills/<name>/` и создаётся из `templates/SKILL.template.md`.

## Готовые скиллы

| Скилл | Статус | Назначение |
|---|---|---|
| [`usb-hid`](../skills/usb-hid/SKILL.md) | ✅ готов, v0.5.5 | Сквозной процесс USB-HID: требования, выбор MCU, дескрипторы, report descriptor, прошивка, enumeration, Linux host, отладка; включая Arduino Nano v3.0/ATmega328PB (V-USB vs USB-UART) и ATmega32U4 (native USB FS: Leonardo/Pro Micro/Teensy, заголовки avr-libc, WDT fix, USB init sequence) |

### Что реализовано в `usb-hid`

- `SKILL.md` v0.5.5: маршрут end-to-end (этапы 0–9), базовый принцип простого устройства по умолчанию (KISS), когда применять / когда не применять, карта скилла, порядок действий, сверка актуальной документации библиотек через Context7 MCP (если доступен; fallback — `curl` к `https://context7.com` только с согласия пользователя), чек-лист проверки результата.
- `references/` (9 файлов): `end-to-end.md`, `hid-descriptors.md`, `report-descriptor.md`, `hid-requests.md`, `firmware-mcu.md`, `linux-host.md`, `debugging.md`, `arduino-nano-v3.md`, `atmega32u4.md`.
- `assets/` (14 файлов): `hid-common.h`, `descriptors-keyboard.c`, `descriptors-mouse.c`, `descriptors-vendor.c`, `report-descriptor-keyboard.hex` (+ `.txt` разбор), `udev-rule-example.rules`, `hidraw-example.c`, `libusb-hid-example.c`, `v-usb-usbconfig-nano.h`, `v-usb-hid-nano-example.c`, `atmega32u4-usb-config.h`, `atmega32u4-descriptors.h`, `atmega32u4-hid-example.c`.
- `scripts/` (6 исполняемых POSIX `sh`): `hid-device-info.sh`, `decode-report-descriptor.sh`, `parse-usbmon-hid.sh`, `check-hid-descriptor.sh`, `check-arduino-nano-hid.sh`, `check-atmega32u4-hid.sh`.

Закрыто по сравнению с первоначальным планом (скелетом): полный сквозной процесс вместо краткой шпаргалки, прошивка MCU (AT89C5131/STM32/RP2040), Linux host (hidraw/hidapi/libusb/usbmon), диагностика симптом → причина → исправление, инструменты разбора report descriptor и дампов usbmon, проверочные скрипты и hex-ассеты. Добавлена поддержка Arduino Nano v3.0 (ATmega328PB): USB-UART мост vs V-USB low-speed HID, аппаратная доработка, fuse/загрузчик, диагностика. Добавлена поддержка ATmega32U4 (native USB 2.0 full-speed): Leonardo/Pro Micro 5V/16MHz и 3.3V/8MHz/Teensy 2.0, DPRAM 1 КБ, EP0 + EP1..EP6, PLL 48 МГц, стеки LUFA/Arduino USB core, дескрипторы HID (`bcdUSB 0x0200`, `wMaxPacketSize ≤ 64`), загрузчик Caterina, диагностика `speed=12`/`bInterfaceClass=03`; заголовки avr-libc USB-стека (`<avr/io.h>`, `<util/delay.h>`, `<avr/interrupt.h>`, `<avr/pgmspace.h>`) и `PROGMEM`-дескрипторы.

## Запланировано (по приоритету)

| Скилл | Приоритет | Назначение |
|---|---|---|
| `usb-descriptors` | высокий | Дескрипторы устройства/конфигурации/интерфейса/строк/OTG; разбор и генерация (USB 2.0/3.x, «USB descriptors») |
| `usb-enumeration` | высокий | Последовательность enumeration, стандартные запросы (`GET_DESCRIPTOR`, `SET_ADDRESS`, `SET_CONFIGURATION`, ...) (USB 2.0/3.x, enumeration) |
| `usb-bus-protocol` | средний | Пакеты, транзакции, PID, CRC5/CRC16, типы передач (control/bulk/interrupt/isochronous) (USB 2.0/3.x, bus protocol) |
| `usb-linux-host` | средний | Работа с USB из user-space: libusb, hidraw, usbmon, `lsusb`, dmesg, udev-правила (Linux USB host stack) |
| `usb-firmware-mcu` | средний | Прошивка USB-периферии MCU (AT89C5131, C8051F320/321, STM32, FTDI и др.) (datasheet/errata MCU) |
| `usb-otg` | низкий | OTG: HNP, SRP, дескриптор OTG (USB OTG Supplement) |
| `usb-hubs` | низкий | Хаб-дескриптор, запросы к портам/хабам (USB 2.0/3.x, hub class requests) |

## Идеи / отложено

- `usb-c-pd` — USB Type-C / Power Delivery (спецификации USB Type-C и USB Power Delivery).
- `usb-audio` / `usb-cdc` — классовые скиллы (CDC ACM, Audio), если появятся задачи. CDC ACM (в т.ч. USB-UART мосты CH340/FT232/CP210x; CDC ACM на ATmega32U4 и загрузчик Caterina) — не HID; см. [`../skills/usb-hid/references/arduino-nano-v3.md`](../skills/usb-hid/references/arduino-nano-v3.md) и [`../skills/usb-hid/references/atmega32u4.md`](../skills/usb-hid/references/atmega32u4.md).
- `usb-fuzzing` — фаззинг/аудит USB-стека (usb-fuzzer, syzkaller).
- ~~Инструменты анализа дампов usbmon и HID report descriptor~~ — закрыто в [`usb-hid`](../skills/usb-hid/SKILL.md) (`scripts/parse-usbmon-hid.sh`, `scripts/decode-report-descriptor.sh`).

## Критерии готовности скилла

- Валидный frontmatter (`name`, `description`), `name` = имя каталога.
- `SKILL.md` содержит: когда применять, карту скилла, ключевые шаги, ссылки на `references/`.
- Ссылки на источники (USB 2.0/3.x / USB HID / USB HID Usage Tables / документация Linux / datasheet).
- `./tools/validate-skills.sh` проходит.
- Проверено на реальном устройстве или дампе, если применимо.
