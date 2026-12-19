# HID Class Requests

> Справочник по HID-запросам класса: таблицы полей, boot/report protocol, обработка
> в прошивке, примеры для Linux (libusb/hidraw ioctl) и дамп `usbmon`.

## 1. Сводная таблица запросов

Все HID-запросы класса адресуются **интерфейсу** (`bmRequestType` = `0x21`/`0xA1`).

| Запрос | `bRequest` | `bmRequestType` | `wValue` | `wIndex` | `wLength` | Направление |
|---|---|---|---|---|---|---|
| `GET_REPORT` | `0x01` | `0xA1` | `(ReportType << 8) \| ReportID` | interface | длина отчёта | Device → Host |
| `GET_IDLE` | `0x02` | `0xA1` | `ReportID` | interface | `1` | Device → Host |
| `GET_PROTOCOL` | `0x03` | `0xA1` | `0` | interface | `1` | Device → Host |
| `SET_REPORT` | `0x09` | `0x21` | `(ReportType << 8) \| ReportID` | interface | длина отчёта | Host → Device |
| `SET_IDLE` | `0x0A` | `0x21` | `(Duration << 8) \| ReportID` | interface | `0` | Host → Device |
| `SET_PROTOCOL` | `0x0B` | `0x21` | `Protocol` (`0`/`1`) | interface | `0` | Host → Device |

Расшифровка `bmRequestType`:

- `0xA1` = `1010 0001`: direction IN (бит 7), class (биты 6:5 = 01), interface (биты 4:0 = 00001);
- `0x21` = `0010 0001`: direction OUT, class, interface.

> По USB HID 1.11 §7.2 `bmRequestType` для HID-запросов — `10100001b`/`00100001b`
> (`0xA1`/`0x21`); значения `bRequest` — по той же таблице.

## 2. Report Type в `wValue`

Старший байт `wValue` (биты 8..15) для `GET_REPORT`/`SET_REPORT`:

| Report Type | Значение | Отчёт | Примечание |
|---|---|---|---|
| Input | `0x01` | Устройство → хост | Обычно приходит по interrupt IN, но можно запросить через EP0 |
| Output | `0x02` | Хост → устройство | Обычно передаётся на interrupt OUT или `SET_REPORT` |
| Feature | `0x03` | Оба направления | Только через control transfer (`GET_REPORT`/`SET_REPORT`) |
| `0x04–0xFF` | — | — | Зарезервировано |

Младший байт `wValue` — `Report ID` (`0x00`, если Report ID не используется).

Примеры `wValue`:

| Цель | `wValue` |
|---|---|
| Input report, без Report ID | `0x0100` |
| Output report, без Report ID | `0x0200` |
| Feature report, без Report ID | `0x0300` |
| Feature report, Report ID = 2 | `0x0302` |
| Input report, Report ID = 1 | `0x0101` |

## 3. Семантика запросов

### 3.1. GET_REPORT (`0x01`)

- Хост получает отчёт через EP0, не дожидаясь interrupt IN.
- Обязателен для HID-устройств; для устройств, передающих данные только через
  interrupt IN, его обработку на практике можно опустить, но большинство хостов
  всё равно запрашивают его при инициализации.
- `wLength` — длина отчёта; устройство возвращает не больше `wLength` байт,
  а при коротком/неполном последнем пакете — корректную длину.

### 3.2. SET_REPORT (`0x09`)

- Хост передаёт Output- или Feature-отчёт через EP0.
- Если устройство не поддерживает `SET_REPORT`, оно может отвечать STALL.
- Для Output-отчётов, которые также идут через interrupt OUT, данные должны
  обновлять тот же буфер, что и interrupt OUT.

### 3.3. GET_IDLE (`0x02`) / SET_IDLE (`0x0A`)

- `SET_IDLE`: `wValue` = `(Duration << 8) | ReportID`, `wLength = 0`.
  - `Duration = 0` — «бесконечная пауза»: устройство шлёт отчёт только при изменении.
  - `Duration != 0` — период в единицах 4 мс; устройство повторяет отчёт,
    если данных нет (с точностью ±10%).
  - `ReportID = 0` — установка для всех отчётов интерфейса.
- `GET_IDLE`: `wValue = ReportID`, `wLength = 1`; возвращает 1 байт duration.
- Типовые значения: клавиатура — `500` (500 × 4 мс = 2 с до начала повтора),
  мышь/джойстик — `0` (только по изменению).
- Idle rate влияет на периодичность **interrupt IN**; `SET_IDLE` не должен
  ломать заполнение FIFO и флаг готовности.

### 3.4. GET_PROTOCOL (`0x03`) / SET_PROTOCOL (`0x0B`)

- Используются только **boot-устройствами** (`bInterfaceSubClass = 1`).
- `SET_PROTOCOL`: `wValue = 0` — boot protocol, `wValue = 1` — report protocol;
  `wLength = 0`.
- `GET_PROTOCOL`: `wLength = 1`, возвращает текущий протокол (`0`/`1`).
- Boot protocol задаёт фиксированные форматы:
  - клавиатура (`bInterfaceProtocol = 1`): 8 байт input — модификаторы, reserved,
    6 keycodes; 1 байт output — 5 LED; рекомендованный `bMaxPacketSize = 8`;
  - мышь (`bInterfaceProtocol = 2`): 3 байта input — buttons, X, Y (±127);
    расширение с колесом добавляет 4-й байт; рекомендованный `bMaxPacketSize = 4`.
- Для non-boot устройств (`bInterfaceSubClass = 0`) запросы не обязательны;
  ответ STALL допустим.

## 4. Обработка в прошивке

### 4.1. EP0 state machine

Типовая последовательность для setup-транзакции:

1. Прерывание EP0 (`RXSETUP`) → прочитать 8 байт setup-пакета:
   `bmRequestType`, `bRequest`, `wValue` (LE), `wIndex` (LE), `wLength` (LE).
2. Определить направление:
   - IN (бит 7 = 1): device → host, data stage — EP0 IN;
   - OUT (бит 7 = 0) и `wLength > 0`: host → device, data stage — EP0 OUT;
   - OUT и `wLength == 0`: только status stage.
3. Для IN: разбить ответ на пакеты по `bMaxPacketSize0` (у AT89C5131 — 32 байта),
   выставить `TXRDY`, дождаться `TXCMPL`; при длине, кратной `bMaxPacketSize0`,
   отправить ZLP.
4. Для OUT с данными: принять `wLength` байт, затем status stage (IN ZLP).
5. Для запроса без данных: status stage (IN ZLP для OUT-запроса; OUT ZLP для IN-запроса).
6. Неизвестный запрос → `STALL`: выставить `STALLRQ`, дождаться `STALLED`,
   снять флаги.

### 4.2. STALL, NAK, wLength

| Ситуация | Действие | Комментарий |
|---|---|---|
| Неизвестный `bRequest`/`wValue`/`wIndex` | STALL | `default:` в `switch` обработчика setup |
| `wLength` больше данных | Отправить сколько есть, затем ZLP/status | Не переполнять буфер |
| `wLength` меньше данных | Отправить ровно `wLength` байт | Хост может запросить первые 8/9 байт |
| Данных нет (interrupt IN) | NAK | NAK — штатная ситуация «ещё не готово» |
| Ошибка/неподдерживаемый отчёт | STALL | STALL — ошибка, не «подождите» |
| Неверный `Report ID` в `wValue` | STALL (или игнор) | Согласовать с report descriptor |
| `SET_IDLE` с `Report ID != 0` при отсутствии ID | STALL или применить ко всем | Зависит от реализации |

Важно: `wLength` в setup-пакете — little-endian; при чтении из FIFO байты идут
`wLengthL`, затем `wLengthH`. В C51-примерах для перестановки байт применяют
макрос вида `wSWAP()`.

### 4.3. Таблица обработчиков (C-псевдокод)

```c
/* usb_read_request(): чтение setup-пакета и диспетчеризация */
switch (bRequest) {
case 0x01: /* GET_REPORT   */ usb_hid_get_report();   break;
case 0x02: /* GET_IDLE     */ usb_hid_get_idle();     break;
case 0x03: /* GET_PROTOCOL */ usb_hid_get_protocol(); break;
case 0x09: /* SET_REPORT   */ usb_hid_set_report();   break;
case 0x0A: /* SET_IDLE     */ usb_hid_set_idle();     break;
case 0x0B: /* SET_PROTOCOL */ usb_hid_set_protocol(); break;
default:   STALL(); break;
}
```

Обработчики проверяют `bmRequestType` (`0xA1`/`0x21`), номер интерфейса в
`wIndex`, допустимость `Report ID` и длину `wLength`.

## 5. Примеры control transfer на Linux

### 5.1. libusb (GET_REPORT / SET_REPORT / SET_IDLE)

```c
#include <libusb.h>
#include <stdint.h>

/* GET_REPORT: Input, без Report ID */
int hid_get_report(libusb_device_handle *h, uint8_t iface, uint8_t *buf, int len) {
    uint16_t wValue = (0x01 << 8) | 0x00; /* Input, Report ID 0 */
    int rc = libusb_control_transfer(
        h,
        0xA1,        /* bmRequestType: class, interface, IN */
        0x01,        /* GET_REPORT */
        wValue,
        iface,
        buf,
        (uint16_t)len,
        1000);
    return rc;
}

/* SET_IDLE: duration=0, все отчёты */
int hid_set_idle(libusb_device_handle *h, uint8_t iface, uint8_t duration) {
    uint16_t wValue = (uint16_t)duration << 8;
    return libusb_control_transfer(h, 0x21, 0x0A, wValue, iface, NULL, 0, 1000);
}

/* SET_REPORT: Feature, Report ID 2 */
int hid_set_feature(libusb_device_handle *h, uint8_t iface,
                    const uint8_t *buf, int len) {
    uint16_t wValue = (0x03 << 8) | 0x02;
    return libusb_control_transfer(h, 0x21, 0x09, wValue, iface,
                                   (unsigned char *)buf, (uint16_t)len, 1000);
}
```

Перед control transfer к интерфейсу HID обычно требуется отсоединить `usbhid`:

```c
if (libusb_kernel_driver_active(h, iface) == 1)
    libusb_detach_kernel_driver(h, iface);
/* ... запросы ... */
libusb_attach_kernel_driver(h, iface);
```

### 5.2. hidraw ioctl

Через `/dev/hidrawN` доступны feature-отчёты и чтение input-отчётов:

```c
#include <linux/hidraw.h>
#include <sys/ioctl.h>

struct hidraw_report_descriptor desc;
int fd = open("/dev/hidraw0", O_RDWR);

/* Report descriptor */
ioctl(fd, HIDIOCGRDESCSIZE, &desc.size);
ioctl(fd, HIDIOCGRDESC, &desc);

/* Feature report: Report ID 2, длина 4 байта */
uint8_t report[5] = { 0x02, 1, 2, 3, 4 }; /* [0] = Report ID */
ioctl(fd, HIDIOCSFEATURE(sizeof(report)), report);

/* Input report */
uint8_t in[64];
read(fd, in, sizeof(in));
```

Особенности hidraw:

- для `HIDIOCGFEATURE`/`HIDIOCSFEATURE` буфер начинается с Report ID,
  даже если устройство его не использует (тогда `[0] = 0`);
- `HIDIOCGRAWINFO` возвращает VID/PID;
- `HIDIOCSREPORT`/`HIDIOCGREPORT` — output/input через hidraw (зависят от ядра);
- `usbhid` должен быть привязан к устройству; если драйвер отсоединён
  (libusb), hidraw-узел исчезнет.

## 6. Дамп usbmon

Просмотр (справочно):

> Загрузка модуля `usbmon` и монтирование `debugfs` меняют состояние хоста,
> требуют прав root и выполняются только с явного подтверждения пользователя
> (см. [`linux-host.md`](linux-host.md) §5.1; там же проверка текущего
> состояния). Предпочтительно читать уже доступный интерфейс usbmon.

```bash
lsusb -t                             # найти номер шины и порт
cat /sys/kernel/debug/usb/usbmon/1u  # чтение требует прав root/capabilities
# или в Wireshark — интерфейс usbmon0/usbmonN (Linux)
```

Пример разбора запроса `SET_IDLE` (1 интерфейс, duration 0) на шине:

```text
# URB submit / complete, направление control OUT, device 1-1
ffff... S Ci:1:002:2 -115 16 <
ffff... C Ci:1:002:2 0 16 >
```

Полезные поля в выводе usbmon:

- `S` — submit, `C` — complete, `Ci`/`Co` — control IN/OUT;
- `s` — номер setup-пакета: `s 21 0a 00 00 00 00 00 00`;
- `s21 0a 0000 0000 0000` — `bmRequestType=0x21`, `bRequest=0x0a`,
  `wValue=0x0000`, `wIndex=0x0000`, `wLength=0x0000`;
- `-115` — статус `-EINPROGRESS` (норма для submit);
- `0` в complete — успешное завершение.

Типичные setup-пакеты HID:

| Запрос | Setup-пакет (hex) |
|---|---|
| `SET_IDLE` duration=0, all | `21 0a 00 00 00 00 00 00` |
| `SET_PROTOCOL` boot (0) | `21 0b 00 00 00 00 00 00` |
| `GET_PROTOCOL` | `a1 03 00 00 00 00 01 00` |
| `GET_REPORT` Input, len 4 | `a1 01 00 01 00 00 04 00` |
| `SET_REPORT` Feature ID=2, len 4 | `21 09 02 03 00 00 04 00` |
| `GET_IDLE` Report ID 0 | `a1 02 00 00 00 00 01 00` |

## 7. Boot vs Report protocol

| Аспект | Boot protocol | Report protocol |
|---|---|---|
| Включение | `SET_PROTOCOL(0)` | `SET_PROTOCOL(1)` или по умолчанию после `SET_CONFIGURATION` |
| Формат | Фиксированный (клавиатура/мышь) | Описан в report descriptor |
| Обязателен | Для `SubClass=1` | Для `SubClass=0` (единственный) |
| `GET_REPORT`/`SET_REPORT` | Работают | Работают |
| Report ID | Не используется | Может использоваться |
| Типичное применение | BIOS/UEFI, загрузчики | ОС с HID-драйвером |

После `SET_CONFIGURATION` устройство должно находиться в **report protocol**,
если оно boot-совместимое; `SET_PROTOCOL(0)` переводит его в boot-режим до
следующего сброса или `SET_PROTOCOL(1)`.

## 8. Чек-лист

- [ ] `bmRequestType` = `0xA1`/`0x21` для всех HID-запросов класса.
- [ ] `wValue` кодирует Report Type (`1/2/3`) и Report ID корректно.
- [ ] `wIndex` = номер интерфейса HID.
- [ ] `GET_REPORT`/`SET_REPORT` работают для описанных в дескрипторе отчётов.
- [ ] `SET_IDLE`/`GET_IDLE` сохраняют и возвращают duration; `0` — без повторов.
- [ ] Boot-устройство поддерживает `GET_PROTOCOL`/`SET_PROTOCOL` и boot-формат.
- [ ] Неизвестные запросы завершаются STALL, а не зависанием.
- [ ] `wLength` проверяется, буферы не переполняются.
- [ ] Короткие/кратные `bMaxPacketSize0` ответы завершаются корректно (ZLP).
- [ ] `SET_IDLE` не ломает периодичность interrupt IN.
- [ ] Дамп usbmon подтверждает ожидаемые setup-пакеты и статусы.

## 9. Источники

- USB HID 1.11/1.12, §7.2 (class requests), Appendix B (boot protocol); USB HID Usage Tables.
- USB 2.0/3.x, §8.5 (control transfer), §9.4 (стандартные запросы).
- Документация ядра Linux: `Documentation/usb`, `Documentation/hid`, `hidraw`, `usbmon`, `usbhid`.
- Документация libusb 1.0, hidapi, hid-tools, usbhid-dump.
- Datasheet и errata конкретных MCU (AT89C5131, C8051F320/321, AT90USB, STM32, RP2040); официальные app notes MCU.
- Смежные файлы: [`hid-descriptors.md`](hid-descriptors.md),
  [`report-descriptor.md`](report-descriptor.md), [`firmware-mcu.md`](firmware-mcu.md).
