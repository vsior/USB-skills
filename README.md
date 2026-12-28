# USB-skills

Набор [Agent Skills](https://www.skills.sh/) для разработки, отладки и reverse-engineering USB-устройств на Linux (C/Clang).
Первый скилл — [`skills/usb-hid`](skills/usb-hid/SKILL.md) (готов, v0.5.5; включая Arduino Nano v3.0/ATmega328PB — V-USB vs USB-UART, и ATmega32U4 — native USB FS: Leonardo/Pro Micro/Teensy, заголовки avr-libc, фикс Watchdog и последовательности инициализации USB); далее планируются другие USB-скиллы (см. [`docs/ROADMAP.md`](docs/ROADMAP.md)).

## Скиллы

| Скилл | Статус | Назначение |
|---|---|---|
| [`usb-hid`](skills/usb-hid/SKILL.md) | ✅ готов, v0.5.5 | Сквозной процесс USB-HID: требования → выбор MCU → дескрипторы → report descriptor → прошивка → enumeration → Linux host → отладка; включая Arduino Nano v3.0/ATmega328PB (V-USB vs USB-UART) и ATmega32U4 (native USB FS: Leonardo/Pro Micro/Teensy, заголовки avr-libc, WDT disable, USB init sequence, KISS) |

## Структура репозитория

```text
USB-skills/
├── AGENTS.md                     # правила для AI-агентов, работающих в этом репозитории
├── README.md                     # этот файл
├── LICENSE                       # лицензия
├── .gitignore
├── templates/
│   └── SKILL.template.md         # шаблон SKILL.md для новых скиллов
├── tools/
│   └── validate-skills.sh        # проверка frontmatter и структуры всех скиллов
├── docs/
│   └── ROADMAP.md                # план будущих USB-скиллов
└── skills/
    └── usb-hid/                  # USB-HID: сквозной процесс создания и взаимодействия с устройством
        ├── SKILL.md              # точка входа: маршрут end-to-end, карта скилла, порядок действий
        ├── references/           # 9 справочников: end-to-end, hid-descriptors, report-descriptor,
        │                         #   hid-requests, firmware-mcu, linux-host, debugging,
        │                         #   arduino-nano-v3, atmega32u4
        ├── scripts/              # 6 утилит: hid-device-info, decode-report-descriptor,
        │                         #   parse-usbmon-hid, check-hid-descriptor,
        │                         #   check-arduino-nano-hid, check-atmega32u4-hid
        └── assets/               # шаблоны: C-заголовок/дескрипторы, примеры hidraw/libusb,
                                  #   hex report descriptor, udev-правила,
                                  #   V-USB usbconfig/пример для ATmega328PB,
                                  #   конфигурация/дескрипторы/скелет для ATmega32U4
```

### Состав скилла `usb-hid`

- **Маршрут end-to-end** (этапы 0–9): требования, выбор MCU, инструменты, дескрипторы, report
  descriptor, прошивка, enumeration, Linux host, обмен отчётами, отладка/приёмка.
- **Базовый принцип KISS / простое устройство по умолчанию**: 1 конфигурация, 1 интерфейс,
  минимальный скелет Control EP0 + Interrupt IN/OUT, лаконичный Report Descriptor без лишних
  Report ID, прямой код без тяжелых абстракций и оверинжиниринга.
- **Ветка Arduino Nano v3.0 / ATmega328PB**: USB-UART мост (виртуальный COM-порт, не HID)
  vs V-USB low-speed HID с аппаратной доработкой (D+ PD2/INT0, D− PD4, pull-up на D−,
  стабилитроны, кварц 16 МГц), fuse/загрузчик и диагностика.
- **Ветка ATmega32U4 / native USB FS**: Arduino Leonardo, Pro Micro 5V/16MHz и
  3.3V/8MHz, Teensy 2.0; встроенный USB 2.0 FS контроллер (DPRAM 1 КБ, EP0 + EP1..EP6,
  PLL 48 МГц), стеки LUFA/Arduino USB core, дескрипторы HID (`bcdUSB 0x0200`,
  `wMaxPacketSize ≤ 64`), загрузчик Caterina (двойной сброс, `/dev/ttyACM*`,
  `avrdude -c avr109`), отключение сторожевого таймера (WDT) на раннем этапе старта (`.init3` / `MCUSR = 0; wdt_disable();`) во избежание бутлупа,
  строгая последовательность инициализации USB (`REGCR`, `USBCON = (1<<USBE)|(1<<FRZCLK)`, `PLLCSR`, `USBCON &= ~(1<<FRZCLK)`, `UDCON = 0`),
  заголовки avr-libc для USB-стека (`<avr/io.h>`, `<avr/wdt.h>`, `<util/delay.h>`, `<avr/interrupt.h>`, `<avr/pgmspace.h>`), диагностика
  (`speed=12`, `bInterfaceClass=03`).
- **Context7 MCP** (если подключён в клиенте): сверка актуального API библиотек
  (`libusb`, `hidapi`, `hid-tools`, `TinyUSB`, `LUFA`, `avr-libc`, ядро Linux) через
  `resolve-library-id` + `query-docs`; если MCP недоступен — `curl` к `https://context7.com`
  только после уточнения у пользователя с показом точного URL запроса; приоритет при
  расхождении — у спецификаций,
  документации ядра и datasheet/errata MCU.
- **`references/`**: [`end-to-end.md`](skills/usb-hid/references/end-to-end.md),
  [`hid-descriptors.md`](skills/usb-hid/references/hid-descriptors.md),
  [`report-descriptor.md`](skills/usb-hid/references/report-descriptor.md),
  [`hid-requests.md`](skills/usb-hid/references/hid-requests.md),
  [`firmware-mcu.md`](skills/usb-hid/references/firmware-mcu.md),
  [`linux-host.md`](skills/usb-hid/references/linux-host.md),
  [`debugging.md`](skills/usb-hid/references/debugging.md),
  [`arduino-nano-v3.md`](skills/usb-hid/references/arduino-nano-v3.md),
  [`atmega32u4.md`](skills/usb-hid/references/atmega32u4.md).
- **`assets/`**: [`hid-common.h`](skills/usb-hid/assets/hid-common.h) (константы HID),
  [`descriptors-keyboard.c`](skills/usb-hid/assets/descriptors-keyboard.c),
  [`descriptors-mouse.c`](skills/usb-hid/assets/descriptors-mouse.c),
  [`descriptors-vendor.c`](skills/usb-hid/assets/descriptors-vendor.c),
  [`report-descriptor-keyboard.hex`](skills/usb-hid/assets/report-descriptor-keyboard.hex) и
  [`report-descriptor-keyboard.hex.txt`](skills/usb-hid/assets/report-descriptor-keyboard.hex.txt),
  [`udev-rule-example.rules`](skills/usb-hid/assets/udev-rule-example.rules),
  [`hidraw-example.c`](skills/usb-hid/assets/hidraw-example.c),
  [`libusb-hid-example.c`](skills/usb-hid/assets/libusb-hid-example.c),
  [`v-usb-usbconfig-nano.h`](skills/usb-hid/assets/v-usb-usbconfig-nano.h),
  [`v-usb-hid-nano-example.c`](skills/usb-hid/assets/v-usb-hid-nano-example.c),
  [`atmega32u4-usb-config.h`](skills/usb-hid/assets/atmega32u4-usb-config.h),
  [`atmega32u4-descriptors.h`](skills/usb-hid/assets/atmega32u4-descriptors.h),
  [`atmega32u4-hid-example.c`](skills/usb-hid/assets/atmega32u4-hid-example.c).
- **`scripts/`** (POSIX `sh`, только чтение/разбор):
  [`hid-device-info.sh`](skills/usb-hid/scripts/hid-device-info.sh),
  [`decode-report-descriptor.sh`](skills/usb-hid/scripts/decode-report-descriptor.sh),
  [`parse-usbmon-hid.sh`](skills/usb-hid/scripts/parse-usbmon-hid.sh),
  [`check-hid-descriptor.sh`](skills/usb-hid/scripts/check-hid-descriptor.sh),
  [`check-arduino-nano-hid.sh`](skills/usb-hid/scripts/check-arduino-nano-hid.sh),
  [`check-atmega32u4-hid.sh`](skills/usb-hid/scripts/check-atmega32u4-hid.sh).

## Формат скилла

Каждый скилл — каталог `skills/<name>/` с файлом `SKILL.md`:

```yaml
---
name: usb-hid                      # = имя каталога, lowercase, дефисы
description: Use when ...          # когда агенту применять скилл
license: MIT
metadata:
  author: ...
  version: "0.1.0"
---
```

- `name` обязан совпадать с именем каталога скилла.
- `description` пишется так, чтобы модель могла выбрать скилл по запросу пользователя (начинайте с `Use when ...`).
- `SKILL.md` держим компактным; объёмные материалы — в `references/*.md`, шаблоны — в `assets/`, утилиты — в `scripts/`.

## Установка и публикация (skills.sh)

```bash
# поиск по реестру
npx skills find "usb hid"

# установка из этого репозитория (owner/repo@skill)
npx skills add vsior/USB-skills@usb-hid -g -y

# установка всей коллекции
npx skills add vsior/USB-skills -g -y

# проверка/обновление установленных скиллов
npx skills check
npx skills update
```

Для индексации в [skills.sh](https://www.skills.sh/) достаточно публичного GitHub-репозитория с файлами `SKILL.md`.

## Проверка репозитория

```bash
./tools/validate-skills.sh
```

Скрипт проверяет наличие `SKILL.md`, корректность frontmatter (`name`, `description`, совпадение `name` с именем каталога) и отсутствие пустых ссылок на `references/`.

## Источники

- Спецификации USB 2.0/3.x, USB HID 1.11/1.12, USB HID Usage Tables.
- Документация ядра Linux (`Documentation/usb`, hidraw, usbmon, usbhid), libusb/hidapi/hid-tools.
- Datasheet/errata конкретного MCU и официальные app notes — приоритет у реального чипа.
- Datasheet ATmega328PB (Microchip), документация V-USB (Objective Development), схема Arduino Nano v3.0 конкретного производителя, datasheet CH340/FT232/CP210x/PL2303.
- Datasheet ATmega32U4 (Microchip) и errata, документация avr-libc (`<avr/io.h>`, `<util/delay.h>`, `<avr/interrupt.h>`, `<avr/pgmspace.h>`), документация LUFA и Arduino USB core, документация Caterina, схемы Arduino Leonardo, Pro Micro 5V/16MHz и 3.3V/8MHz, Teensy 2.0.
