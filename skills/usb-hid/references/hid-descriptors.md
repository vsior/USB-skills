# HID Descriptors: HID-дескриптор и configuration descriptor

> Справочник по дескрипторам USB-HID устройства: поля, размеры, порядок следования,
> hex-примеры и сверка через `lsusb -v`.

## 1. HID-дескриптор (`bDescriptorType = 0x21`)

Возвращается в составе configuration descriptor сразу после interface descriptor
(до endpoint descriptor'ов). Отдельно запрашивается через `GET_DESCRIPTOR`
с `wValue = 0x2100`.

| Смещение | Поле | Размер | Значение / пример | Комментарий |
|---|---|---|---|---|
| 0 | `bLength` | 1 | `9` (для одного report descriptor) | 6 + 3 × `bNumDescriptors` |
| 1 | `bDescriptorType` | 1 | `0x21` | HID |
| 2 | `bcdHID` | 2 | `0x0111` (HID 1.11), `0x0110`, `0x0100` | Версия спецификации HID, little-endian |
| 4 | `bCountryCode` | 1 | `0x00` | 0 — без локализации; клавиатуры могут задавать код страны |
| 5 | `bNumDescriptors` | 1 | `1` | Обычно 1 — только Report; может быть Physical |
| 6 | `bDescriptorType` | 1 | `0x22` | Тип первого классового дескриптора (Report) |
| 7 | `wDescriptorLength` | 2 | `0x0017` (23) | Длина report descriptor в байтах, little-endian |
| 9 | (опционально) `bDescriptorType` | 1 | `0x23` | Physical descriptor, если `bNumDescriptors > 1` |
| 10 | (опционально) `wDescriptorLength` | 2 | — | Длина дополнительного дескриптора |

Правила:

- `wDescriptorLength` — **точная** длина массива report descriptor, иначе хост
  прочитает лишние байты или обрежет дескриптор.
- `bcdHID` — версия HID, а не USB; для HID 1.11 — `0x0111` (байты `11 01`).
- Если `bNumDescriptors > 1`, пары `bDescriptorType`/`wDescriptorLength`
  повторяются; для Report-дескриптора хост использует первую пару с типом `0x22`.
- Report descriptor **не входит** в configuration descriptor; он запрашивается
  отдельно (`wValue = 0x2200`, `wIndex = номер интерфейса`).

## 2. Interface descriptor: класс, подкласс, протокол

| Поле | Размер | Значение для HID | Комментарий |
|---|---|---|---|
| `bInterfaceClass` | 1 | `0x03` | HID |
| `bInterfaceSubClass` | 1 | `0x00` — non-boot, `0x01` — boot | `2..255` зарезервировано |
| `bInterfaceProtocol` | 1 | `0` — нет, `1` — Keyboard, `2` — Mouse | Для non-boot должен быть `0` |
| `bNumEndpoints` | 1 | `1` или `2` | Минимум interrupt IN; OUT — опционален |

Boot-интерфейс (`SubClass=1`) обязан поддерживать boot protocol (фиксированные
форматы клавиатуры/мыши) и запросы `GET_PROTOCOL`/`SET_PROTOCOL`. Устройство может
одновременно иметь boot-интерфейс и обычный интерфейс с report protocol.

## 3. Device descriptor и `bMaxPacketSize0`

| Поле | Размер | Пример | Комментарий |
|---|---|---|---|
| `bLength` | 1 | `18` (`0x12`) | |
| `bDescriptorType` | 1 | `0x01` | Device |
| `bcdUSB` | 2 | `0x0200` | USB 2.0 |
| `bDeviceClass` | 1 | `0x00` | Класс задаётся на уровне интерфейса |
| `bDeviceSubClass` | 1 | `0x00` | |
| `bDeviceProtocol` | 1 | `0x00` | |
| `bMaxPacketSize0` | 1 | `0x20` (32) | Должен быть ≤ размера FIFO EP0 (у AT89C5131 — 32) |
| `idVendor` | 2 | `0x1234` | little-endian |
| `idProduct` | 2 | `0x5678` | little-endian |
| `bcdDevice` | 2 | `0x0100` | Версия устройства |
| `iManufacturer` | 1 | `1` | Индекс строки или 0 |
| `iProduct` | 1 | `2` | Индекс строки или 0 |
| `iSerialNumber` | 1 | `3` | Индекс строки или 0 |
| `bNumConfigurations` | 1 | `1` | |

Допустимые `bMaxPacketSize0` для FS: 8, 16, 32, 64. Для HS — только 64.
При использовании bootloader/DFU `bMaxPacketSize0` и VID/PID могут отличаться
(у AT89C5131 HBL: VID `0x03EB`, PID `0x2FFD`).

## 4. Configuration descriptor: питание и remote wakeup

| Поле | Размер | Пример | Комментарий |
|---|---|---|---|
| `bLength` | 1 | `9` | |
| `bDescriptorType` | 1 | `0x02` | Configuration |
| `wTotalLength` | 2 | `0x0022` (34) | Сумма длин config + interface + HID + endpoints |
| `bNumInterfaces` | 1 | `1` | |
| `bConfigurationValue` | 1 | `1` | Значение для `SET_CONFIGURATION` |
| `iConfiguration` | 1 | `0` | Индекс строки |
| `bmAttributes` | 1 | `0x80` / `0xA0` / `0xC0` | Бит 7 = 1; бит 6 — self-powered; бит 5 — remote wakeup |
| `bMaxPower` | 1 | `0x32` (100 мА) | Единицы 2 мА; `0x32 × 2 = 100` |

`bmAttributes`:

- `0x80` — bus-powered, remote wakeup выключен;
- `0xA0` — bus-powered, remote wakeup включён (бит 5);
- `0xC0` — self-powered, remote wakeup выключен;
- `0xE0` — self-powered, remote wakeup включён.

Remote wakeup нужно не только объявить, но и поддержать в прошивке (пробуждение
шины/линии после suspend); иначе хост может получить некорректное поведение.
Для устройств с питанием от шины следите, чтобы суммарный ток не превышал
выделенный хостом (по умолчанию до 100 мА до конфигурации, до 500 мА после).

## 5. Endpoint descriptor для HID

| Поле | Размер | Пример IN | Пример OUT | Комментарий |
|---|---|---|---|---|
| `bLength` | 1 | `7` | `7` | |
| `bDescriptorType` | 1 | `0x05` | `0x05` | Endpoint |
| `bEndpointAddress` | 1 | `0x81` | `0x02` | Бит 7: 1 = IN; младшие биты — номер EP |
| `bmAttributes` | 1 | `0x03` | `0x03` | 0x03 = Interrupt |
| `wMaxPacketSize` | 2 | `0x0008` | `0x0008` | Для FS interrupt: 1..64 байта |
| `bInterval` | 1 | `0x0A` (10 мс) | `0x0A` | Для FS — период опроса в мс (1..255) |

`wMaxPacketSize` должен вмещать полный отчёт: байт Report ID (если используется)
+ все поля Input/Output. Если отчёт больше одного пакета, хост выполнит несколько
транзакций; для простых HID обычно укладываются в один пакет.

## 6. Полный configuration descriptor: hex-пример

Пример vendor-defined HID устройства: VID `0x1234`, PID `0x5678`,
`bMaxPacketSize0=32`, один интерфейс, HID 1.11, один interrupt IN endpoint,
report descriptor 23 байта.

```text
# Device descriptor (18 байт)
12 01 00 02 00 00 00 20 34 12 78 56 00 01 01 02 03 01

# Configuration descriptor (34 байта = 0x0022)
09 02 22 00 01 01 00 80 32
09 04 00 00 01 03 00 00 00
09 21 11 01 00 01 22 17 00
07 05 81 03 08 00 0A
```

Разбор:

| Смещение | Байты | Что это |
|---|---|---|
| 0x00 | `09 02 22 00 01 01 00 80 32` | Config: 9 байт, `wTotalLength=34`, 1 интерфейс, bus-powered, 100 мА |
| 0x09 | `09 04 00 00 01 03 00 00 00` | Interface 0: 1 endpoint, class `0x03`, subclass 0, protocol 0 |
| 0x12 | `09 21 11 01 00 01 22 17 00` | HID: `bcdHID=0x0111`, 1 descriptor типа `0x22`, длина 23 |
| 0x1B | `07 05 81 03 08 00 0A` | EP `0x81` IN, interrupt, 8 байт, интервал 10 мс |

Сумма длин: 9 + 9 + 9 + 7 = 34 = `0x0022`. Report descriptor (23 байта) в
configuration descriptor не включается.

## 7. Report descriptor: пример и запрос

```text
# 23 байта (0x17), vendor-defined, 4 байта Input + 4 байта Output + 4 байта Feature
06 00 FF 09 01 A1 01 15 00 26 FF 00 75 08 95 04
81 02 91 02 B1 02 C0
```

Запросы `GET_DESCRIPTOR` для HID:

| Что запрашиваем | `bmRequestType` | `bRequest` | `wValue` | `wIndex` | `wLength` |
|---|---|---|---|---|---|
| HID descriptor | `0x81` (standard, interface, device→host) | `0x06` | `0x2100` | номер интерфейса | 9 (или больше) |
| Report descriptor | `0x81` | `0x06` | `0x2200` | номер интерфейса | `wDescriptorLength` |
| Device descriptor | `0x80` | `0x06` | `0x0100` | 0 | 18 |
| Configuration descriptor | `0x80` | `0x06` | `0x0200` | 0 | `wTotalLength` |
| String descriptor | `0x80` | `0x06` | `0x0300 \| индекс` | `0x0409` (язык) | до 255 |

`wValue`: старший байт — тип дескриптора (`0x21` HID, `0x22` Report), младший —
индекс. Поэтому HID-дескриптор — `0x2100`, Report — `0x2200`. `wIndex` для
классовых дескрипторов интерфейса — номер интерфейса (обычно 0).

## 8. Строковые дескрипторы

Формат: `bLength` (1), `bDescriptorType=0x03` (1), далее `bLength-2` байт
строки в UTF-16LE. Индекс 0 зарезервирован под список языков (LANGID).

```text
# Индекс 0: список языков, English (US) = 0x0409
04 03 09 04

# Индекс 1: "ACME" (4 символа, длина 2 + 8 = 10)
0A 03 41 00 43 00 4D 00 45 00

# Индекс 2: "HID Demo" (8 символов, длина 2 + 16 = 18)
12 03 48 00 49 00 44 00 20 00 44 00 45 00 4D 00 4F 00

# Индекс 3: "0001" (4 символа, длина 10)
0A 03 30 00 30 00 30 00 31 00
```

- `bLength` всегда чётный и равен `2 + 2 × число символов`.
- Русские строки — те же UTF-16LE коды (например, `0x0422` для «Т»), байты
  записываются little-endian (`22 04`).
- Индексы строк в device descriptor (`iManufacturer`, `iProduct`,
  `iSerialNumber`) должны указывать на существующие дескрипторы или быть 0.
- Язык `0x0409` (English US) — безопасный минимум; `0x0419` — Russian.
  Полный список LANGID — в USB HID Usage Tables и документации ОС.

## 9. Сверка через `lsusb -v`

```bash
lsusb -d 1234:5678 -v
```

Ожидаемые фрагменты:

```text
Device Descriptor:
  bLength                18
  bDescriptorType         1
  bcdUSB               2.00
  bDeviceClass            0
  bMaxPacketSize0        32
  idVendor           0x1234
  idProduct          0x5678
  bNumConfigurations      1
  Configuration Descriptor:
    bLength                 9
    bDescriptorType         2
    wTotalLength       0x0022
    bNumInterfaces          1
    bmAttributes         0x80
      (Bus Powered)
    MaxPower              100mA
    Interface Descriptor:
      bLength                 9
      bInterfaceNumber        0
      bNumEndpoints           1
      bInterfaceClass         3 Human Interface Device
      bInterfaceSubClass      0
      bInterfaceProtocol      0 None
      HID Device Descriptor:
        bLength                 9
        bDescriptorType        33
        bcdHID               1.11
        bCountryCode            0 Not supported
        bNumDescriptors         1
        bDescriptorType        34 Report
        wDescriptorLength      23
    Endpoint Descriptor:
      bLength                 7
      bEndpointAddress     0x81  EP 1 IN
      bmAttributes            3
        Transfer Type            Interrupt
      wMaxPacketSize     0x0008  1x 8 bytes
      bInterval              10
```

Команды для дополнительной проверки (справочно; только чтение):

```bash
# Report descriptor из sysfs (если usbhid загружен)
ls /sys/bus/usb/devices/*/report_descriptor
hid-decode /sys/bus/usb/devices/1-1:1.0/report_descriptor

# Через usbhid-dump (hex; требует прав root/capabilities)
sudo usbhid-dump -d 1234:5678 -e descriptor
```

## 10. Типовые ошибки

| Ошибка | Симптом | Исправление |
|---|---|---|
| `wDescriptorLength` не совпадает с длиной массива | Хост обрезает дескриптор или читает мусор | Пересчитать `sizeof(report_desc)` и обновить поле |
| HID-дескриптор после endpoint'а | Часть хостов не находит HID | Ставить HID сразу после interface, до endpoint'ов |
| `wTotalLength` не равен сумме | `lsusb -v` не видит endpoint/HID | Суммировать все вложенные дескрипторы |
| `bMaxPacketSize0` больше FIFO EP0 | Ошибка enumeration | Для AT89C5131 — не больше 32 |
| `bInterfaceProtocol != 0` при `SubClass=0` | Предупреждения/ошибки HID-драйвера | Для non-boot ставить protocol 0 |
| Забыт байт Report ID в `wMaxPacketSize` | Отчёт обрезан/не проходит | Учесть +1 байт в размере пакета |
| `bmAttributes` без бита 7 | Некорректный разбор питания | Устанавливать `0x80` (плюс `0x20` для wakeup) |
| Строка с нечётной длиной | Ошибка `GET_DESCRIPTOR` строки | `bLength = 2 + 2×N`, UTF-16LE |

## 11. Чек-лист

- [ ] HID-дескриптор расположен после interface и до endpoint'ов.
- [ ] `bLength=9`, `bDescriptorType=0x21`, `bNumDescriptors=1`, тип `0x22`.
- [ ] `bcdHID` соответствует версии (обычно `0x0111`).
- [ ] `wDescriptorLength` = фактическая длина report descriptor.
- [ ] `bInterfaceClass=0x03`; subclass/protocol согласованы с boot/non-boot.
- [ ] `wTotalLength` = сумме длин вложенных дескрипторов.
- [ ] `bmAttributes`/`bMaxPower` соответствуют питанию и remote wakeup.
- [ ] `bMaxPacketSize0` ≤ FIFO EP0; `wMaxPacketSize` вмещает отчёт (+ Report ID).
- [ ] `bInterval` соответствует требуемой частоте опроса.
- [ ] Строковые дескрипторы корректны, индексы не выходят за пределы таблицы.
- [ ] `lsusb -v` и `hid-decode` подтверждают структуру.

## 12. Источники

- Спецификации USB 2.0/3.x (дескрипторы, строки, конфигурация), USB HID 1.11/1.12 (HID/Report descriptors),
  USB HID Usage Tables (значения Usage Page/Usage).
- Документация ядра Linux: `Documentation/usb`, `Documentation/hid`, `hidraw`, `usbmon`, `usbhid`.
- Документация libusb 1.0, hidapi, hid-tools, usbhid-dump, usbutils.
- Datasheet и errata конкретных MCU (AT89C5131, C8051F320/321, AT90USB, STM32, RP2040); официальные app notes MCU.
- Смежные файлы: [`report-descriptor.md`](report-descriptor.md),
  [`hid-requests.md`](hid-requests.md), [`firmware-mcu.md`](firmware-mcu.md).
