# План USB-скиллов (ROADMAP)

Скиллы добавляются по мере необходимости. Каждый новый скилл живёт в `skills/<name>/` и создаётся из `templates/SKILL.template.md`.

## Готовые скиллы

| Скилл | Статус | Назначение |
|---|---|---|
| [`usb-hid`](../skills/usb-hid/SKILL.md) | ✅ готов, v0.3.0 | Сквозной процесс USB-HID: требования, выбор MCU, дескрипторы, report descriptor, прошивка, enumeration, Linux host, отладка |

### Что реализовано в `usb-hid`

- `SKILL.md` v0.3.0: маршрут end-to-end (этапы 0–9), когда применять / когда не применять, карта скилла, порядок действий, чек-лист проверки результата.
- `references/` (7 файлов): `end-to-end.md`, `hid-descriptors.md`, `report-descriptor.md`, `hid-requests.md`, `firmware-mcu.md`, `linux-host.md`, `debugging.md`.
- `assets/` (9 файлов): `hid-common.h`, `descriptors-keyboard.c`, `descriptors-mouse.c`, `descriptors-vendor.c`, `report-descriptor-keyboard.hex` (+ `.txt` разбор), `udev-rule-example.rules`, `hidraw-example.c`, `libusb-hid-example.c`.
- `scripts/` (4 исполняемых POSIX `sh`): `hid-device-info.sh`, `decode-report-descriptor.sh`, `parse-usbmon-hid.sh`, `check-hid-descriptor.sh`.

Закрыто по сравнению с первоначальным планом (скелетом): полный сквозной процесс вместо краткой шпаргалки, прошивка MCU (AT89C5131/STM32/RP2040), Linux host (hidraw/hidapi/libusb/usbmon), диагностика симптом → причина → исправление, инструменты разбора report descriptor и дампов usbmon, проверочные скрипты и hex-ассеты.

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
- `usb-audio` / `usb-cdc` — классовые скиллы (CDC ACM, Audio), если появятся задачи.
- `usb-fuzzing` — фаззинг/аудит USB-стека (usb-fuzzer, syzkaller).
- ~~Инструменты анализа дампов usbmon и HID report descriptor~~ — закрыто в [`usb-hid`](../skills/usb-hid/SKILL.md) (`scripts/parse-usbmon-hid.sh`, `scripts/decode-report-descriptor.sh`).

## Критерии готовности скилла

- Валидный frontmatter (`name`, `description`), `name` = имя каталога.
- `SKILL.md` содержит: когда применять, карту скилла, ключевые шаги, ссылки на `references/`.
- Ссылки на источники (USB 2.0/3.x / USB HID / USB HID Usage Tables / документация Linux / datasheet).
- `./tools/validate-skills.sh` проходит.
- Проверено на реальном устройстве или дампе, если применимо.
