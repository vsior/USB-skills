# Диагностика USB-HID на Linux

> Таблица «симптом → причина → проверка/исправление», сбор дампов (`lsusb -v`, `dmesg`,
> `usbmon`, `hid-recorder`, `usbhid-dump`), чтение setup-пакетов и чек-лист.
> Методы доступа — в [`linux-host.md`](linux-host.md), протокол запросов — в
> [`hid-requests.md`](hid-requests.md), дескрипторы — в [`hid-descriptors.md`](hid-descriptors.md).
> Особенности ATmega32U4 (native USB FS, PLL, Caterina) — в [`atmega32u4.md`](atmega32u4.md).

> **Изменения хоста.** Рекомендации «Исправление» и сбор дампов могут
> упоминать загрузку модулей, udev-правила и монтирование `debugfs`. Это
> административные операции: требуются права root, проверка/сохранение
> текущего состояния и явное подтверждение пользователя. Предпочтительные
> безопасные варианты — udev `TAG+="uaccess"` и чтение уже доступного usbmon;
> подробности и предупреждения — в [`linux-host.md`](linux-host.md) (§2.4, §5.1).

## 1. Порядок локализации

1. **Физика/питание**: `dmesg -w`, `lsusb` — устройство вообще появилось?
2. **Enumeration**: `lsusb -v -d VID:PID` — дескрипторы читаются, HID/endpoint'ы корректны?
3. **Класс HID**: `dmesg` — `usbhid`/`hid-generic` привязались, создан `/dev/hidrawN`?
4. **Обмен**: `hidraw`/`hidapi`/`libusb` — input/feature/output отчёты ходят?
5. **Шина**: `usbmon` + Wireshark — где именно STALL/NAK/ошибка длины?

Слои разделяем, чтобы не искать прошивочную ошибку там, где `Permission denied` на hidraw.

## 2. Таблица «симптом → причина → проверка/исправление»

| Симптом | Вероятная причина | Проверка | Исправление |
|---|---|---|---|
| Устройство не видно в `lsusb` | Нет 48 МГц, USB-модуль выключен, нет pull-up на D+, обрыв/полярность D+/D−, нет питания | `dmesg -w`, `lsusb -t`, `lsusb -v`, замер напряжения, осциллограф | Тактирование USB (PLL/кварц), `USBE`/подключение, проверить D+/D− и питание 3,3/5 В |
| `lsusb` видит, но нет дескрипторов; `dmesg`: `device descriptor read/64, error -71` (`EPROTO`) | Ошибка CRC/bitstuff/таймаут EP0, неверный `bMaxPacketSize0`, прошивка не отвечает на SETUP | `dmesg`, `usbmon` (`s 80 06 00 01 ...`) | Сверить `bMaxPacketSize0` с FIFO EP0, обработку `RXSETUP`, `DIR`, `TXRDY`; проверить тактирование 48 МГц |
| `error -110` (`ETIMEDOUT`) при чтении дескриптора | Устройство не отвечает на EP0 / зависло в обработчике | `usbmon`: submit без complete | Проверить state machine EP0, ZLP/status stage, не блокировать основной цикл |
| `error -32` (`EPIPE`/STALL) на `GET_DESCRIPTOR` | Неизвестный тип дескриптора, неверные `wValue`/`wIndex`, STALL вместо ответа | `usbmon`: setup `80 06 00 21 ...` или `... 00 22 ...` | Добавить обработку `HID (0x21)`/`REPORT (0x22)` с `wIndex=interface`, проверить `bmRequestType` |
| `dmesg`: `can't read configurations, error -32` | STALL на configuration descriptor или неверный `wTotalLength` | `usbmon`, `lsusb -v` | Пересчитать `wTotalLength`, проверить little-endian и обработку `wLength` (9 байт, затем полный) |
| `dmesg`: `config 1 has an invalid interface number` / `interface ... has no endpoint` | Ошибка в configuration/interface/endpoint дескрипторе | `lsusb -v -d VID:PID`, hex-дамп | Сверить `bInterfaceNumber`, `bNumEndpoints`, `bLength`, сумму длин |
| `dmesg`: `hid: ... report descriptor ...` / `item ...` / `report descriptor is invalid` | Битый report descriptor, несбалансированные Collection, выход за границы, нулевой Report Size/Count | `hid-decode /sys/.../report_descriptor`, `hidrd-convert` | Исправить item'ы, `Collection`/`End Collection`, Logical Min/Max, размеры |
| `dmesg`: `usbhid: ... couldn't find an input interrupt endpoint` | Нет interrupt IN endpoint или неверный `bmAttributes` | `lsusb -v` | Добавить interrupt IN (`bmAttributes=0x03`, `bEndpointAddress` с битом 7) |
| `hid-generic`/`usbhid` не привязался, hidraw нет | `bInterfaceClass != 0x03`; драйвер не загружен; интерфейс уже занят другим драйвером | `lsusb -v`, `lsmod \| grep usbhid`, `readlink /sys/bus/usb/devices/1-1:1.0/driver` | `bInterfaceClass=0x03`; при необходимости загрузить драйвер `usbhid` (административная операция, только с подтверждения пользователя); проверить `dmesg` о конфликте |
| `/dev/hidrawN` не создан, но `usbhid` привязан | Ошибка разбора report descriptor; нет input report; отключён hidraw в ядре | `dmesg`, `/sys/class/hidraw/`, `CONFIG_HIDRAW` | Исправить report descriptor; проверить конфигурацию ядра |
| `Permission denied` на `/dev/hidrawN` | Нет udev-правила/группы, `uaccess` не активен | `ls -l /dev/hidraw0`, `id`, `getfacl` | udev: рекомендуется `TAG+="uaccess"`; для headless — `MODE="0660", GROUP="plugdev"` по согласованию с администратором; изменение правил — только с подтверждения пользователя; см. [`linux-host.md`](linux-host.md) |
| `Permission denied` на `/dev/bus/usb/...` (libusb) | Нет прав на usbfs | `ls -l /dev/bus/usb/BBB/DDD` | udev `SUBSYSTEM=="usb"` с `TAG+="uaccess"`/`MODE`, либо root |
| `LIBUSB_ERROR_BUSY` | `usbhid` занимает интерфейс | `lsusb -t`, `libusb_kernel_driver_active()` | `libusb_detach_kernel_driver()` до `claim_interface`, вернуть после |
| `EPIPE`/`LIBUSB_ERROR_PIPE` на обмене | Устройство отвечает STALL (неизвестный запрос/отчёт/ID) | `usbmon`, `dmesg` | Реализовать запрос или убрать STALL для штатных случаев; проверить `wValue`/Report ID |
| `ETIMEDOUT`/`-110` на interrupt IN | Устройство не выставило `TXRDY`/данные; неверный `bInterval`; зависание | `usbmon`, отладчик MCU | Выставлять `TXRDY` при заполнении FIFO, проверить прерывания EP и основной цикл |
| Report length mismatch (хост ждёт N байт, приходит M) | `wMaxPacketSize` не вмещает отчёт; не учтён Report ID; `wDescriptorLength`/размеры полей не сходятся | `hid-decode`, `lsusb -v`, hidraw `read()` | Пересчитать `Report Size × Report Count`, `wMaxPacketSize` = отчёт + ID; синхронизировать прошивку и хост |
| Лишний/сдвинутый Report ID | Хост/прошивка не согласны, используется ли нумерация; в hidraw/hidapi забыт байт ID | сравнить report descriptor (`Report ID` item), дамп отчёта | Единая схема: либо ID везде (первый байт), либо нигде; feature-буферы в hidraw/hidapi всегда с `[0]` |
| `bInterfaceClass != 0x03` | Ошибка в interface descriptor или устройство не HID | `lsusb -v -d VID:PID` | Исправить `bInterfaceClass=0x03`, subclass/protocol по назначению |
| Конфликт драйверов (два hidraw/устройство не отвечает) | `libusb` detach не восстановлен, hidapi-libusb vs hidraw, `usbhid` перехватывает запросы | `lsusb -t`, `dmesg`, `ls /dev/hidraw*` | Использовать один путь доступа; вернуть `libusb_attach_kernel_driver()`; не смешивать hidraw и libusb на одном интерфейсе |
| STALL на `SET_IDLE`/`GET_IDLE` | Запрос не реализован в прошивке | `usbmon`: `21 0a 00 00 00 00 00 00` | Реализовать `SET_IDLE`/`GET_IDLE` (или осознанно STALL, если non-boot допускает) |
| STALL на `GET_PROTOCOL`/`SET_PROTOCOL` | Non-boot устройство (`SubClass=0`) или запросы не реализованы | `lsusb -v`, `usbmon` | Для boot (`SubClass=1`) реализовать; для non-boot STALL допустим |
| Boot vs report protocol: неверный формат отчёта в BIOS/загрузчике | Устройство не переключилось в boot-формат по `SET_PROTOCOL(0)` | `usbmon`: `21 0b 00 00 ...` | Поддержать оба формата, переключаться по `SET_PROTOCOL`; после `SET_CONFIGURATION` — report protocol |
| Неправильный `wMaxPacketSize`/`bInterval` | Пакет меньше отчёта или слишком редкий опрос | `lsusb -v`, `usbmon` | `wMaxPacketSize` ≥ отчёта (+ID); `bInterval` 1–10 мс для FS; помнить, что это период опроса, а не idle |
| NAK на interrupt IN | Штатная ситуация «данных нет» | `usbmon`: NAK без ошибки | Не считать ошибкой; NAK управляет потоком, STALL — только ошибка |
| Устройство не отвечает после ZLP/короткого пакета | Неверная обработка `wLength`/ZLP на EP0, не завершён status stage | `usbmon`: data stage без status | Проверить: при `wLength > данных` — отдать данные и ZLP/status; при кратности `bMaxPacketSize0` — ZLP |
| Питание/remote wakeup: устройство пропадает или не будит хост | Превышен ток, неверный `bMaxPower`/`bmAttributes`, нет обработки suspend/resume | `lsusb -v`, `dmesg` (`power`), токоизмерение | `bMaxPower` ≥ реального тока; remote wakeup объявить и реализовать; корректно обрабатывать suspend/resume |
| Плата Arduino Nano видна как CH340/FT232/CP210x, hidraw нет | USB-UART мост, не HID | `lsusb -v`, `dmesg` (`ch341`/`ftdi_sio`/`cp210x`), `speed` в sysfs | Для HID нужна доработка V-USB или плата с native USB; см. [`arduino-nano-v3.md`](arduino-nano-v3.md) |
| `speed=1.5` при ожидании ATmega32U4 | Устройство low-speed (V-USB/ATmega328PB) или USB-UART мост, а не native FS | `cat /sys/bus/usb/devices/*/speed`, `lsusb -v` (`bcdUSB`, VID/PID), схема | Для ATmega32U4 ожидается `speed=12` и `bcdUSB 0x0200`; проверить плату/загрузчик/стек; см. [`atmega32u4.md`](atmega32u4.md) |
| `device descriptor read/64, error -71` (ATmega32U4) | Не включены/не настроены PLL, `UHWCON.UVREGE`, `USBCON.USBE`/`FRZCLK`, неверный кварц 8 vs 16 МГц, неверный `F_CPU` | `lsusb -v`, `dmesg`, `usbmon`; проверить `PLLCSR` (`PINDIV`, `PLLE`, `PLOCK`), снятие `FRZCLK`, `UDCON` attach, кварц | Последовательность PLL/`UVREGE`/`USBE`/`PLOCK`/`FRZCLK`, `F_CPU` по кварцу, `bMaxPacketSize0`; см. [`atmega32u4.md`](atmega32u4.md) |
| ATmega32U4: `lsusb` видит устройство, но нет `/dev/hidrawN` | `bInterfaceClass ≠ 0x03`, `usbhid` не привязан, ошибка report descriptor, нет interrupt IN | `lsusb -v`, `dmesg` (`hid-generic`, `usbhid`), `readlink /sys/bus/usb/devices/.../driver`, `hid-decode` | Проверить `bInterfaceClass=0x03`, HID descriptor `0x21`, endpoint `0x81`, report descriptor; см. [`atmega32u4.md`](atmega32u4.md) |
| Caterina не входит в загрузчик (Leonardo/Pro Micro) | Не выполнен двойной сброс, истекло окно (~8 с), у клона другой загрузчик | `dmesg` (`cdc_acm`, `ttyACM`), `/dev/ttyACM*`, `lsusb -v` (VID/PID загрузчика) | Двойной сброс, окно ~8 с, `avrdude -c avr109 -p m32u4 -P /dev/ttyACM*`; VID/PID загрузчика с оговоркой; у клона — его загрузчик (DFU/собственный); см. [`atmega32u4.md`](atmega32u4.md) |
| `usbmon` пуст / `Permission denied` | `usbmon` не загружен, debugfs не смонтирован, нет root | `lsmod \| grep usbmon`, `mount \| grep debugfs` | чтение с правами root; при необходимости администратор загружает модуль `usbmon` и монтирует `debugfs` (см. [`linux-host.md`](linux-host.md) §5.1; только с подтверждения пользователя) |
| `hid-recorder`/`usbhid-dump` не видят устройство | Нет прав, неверный VID:PID/интерфейс, `usbhid` отсоединён | `lsusb -t`, `id`, `dmesg` | Запуск с правами root, проверить VID:PID и номер интерфейса, вернуть `usbhid` |

## 3. Сбор дампов

Справочно (изменения конфигурации/состояния хоста — только с подтверждения пользователя).

```bash
# 1. Дескрипторы и дерево
lsusb -d 1234:5678 -v > lsusb-v.txt
lsusb -t

# 2. Ядро (ошибки enumeration/hid)
dmesg -T | grep -iE 'usb|hid|usbhid' > dmesg-usb.txt

# 3. Report descriptor и разбор
sudo usbhid-dump -d 1234:5678 -e descriptor > rdesc.bin
hid-decode rdesc.bin                       # или hidrd-convert -i hex -o spec
xxd /sys/bus/usb/devices/1-1:1.0/report_descriptor

# 4. Поток input-отчётов
sudo timeout 5 usbhid-dump -d 1234:5678 -e stream -i 0 > stream.txt
sudo timeout 5 hid-recorder /dev/hidraw0 > hidraw.txt

# 5. Шина (setup-пакеты, STALL/NAK, данные)
# Справочно: модуль usbmon и debugfs должны быть уже доступны; их загрузка/
# монтирование меняют состояние хоста, требуют root и подтверждения пользователя
# (проверить: lsmod | grep usbmon, mount | grep debugfs; см. linux-host.md §5.1).
# Чтение дампа требует прав root/capabilities:
timeout 10 cat /sys/kernel/debug/usb/usbmon/0u > usbmon.txt
# или в Wireshark: интерфейс usbmon0/usbmonN, фильтр
#   usb.idVendor == 0x1234 && usb.idProduct == 0x5678
```

## 4. Как читать setup-пакеты

Setup-пакет — 8 байт: `bmRequestType bRequest wValue(L) wValue(H) wIndex(L) wIndex(H) wLength(L) wLength(H)`.

`bmRequestType`:

| Бит(ы) | Значение |
|---|---|
| 7 | 0 — OUT (host→device), 1 — IN (device→host) |
| 6:5 | `00` standard, `01` class, `10` vendor |
| 4:0 | `00000` device, `00001` interface, `00010` endpoint, `00011` other |

Типовые setup-пакеты HID:

| Запрос | Setup (hex) | Что ожидать |
|---|---|---|
| `GET_DESCRIPTOR` Device (18) | `80 06 00 01 00 00 12 00` | 18 байт device descriptor |
| `GET_DESCRIPTOR` Config (9, затем полный) | `80 06 00 02 00 00 09 00` | 9 байт, затем `wTotalLength` |
| `GET_DESCRIPTOR` HID | `81 06 00 21 00 00 09 00` | HID descriptor `0x21` |
| `GET_DESCRIPTOR` Report | `81 06 00 22 00 00 <len> 00` | report descriptor |
| `SET_ADDRESS` | `00 05 <addr> 00 00 00 00 00` | status stage без данных |
| `SET_CONFIGURATION(1)` | `00 09 01 00 00 00 00 00` | status stage, затем interrupt EP |
| `SET_IDLE` duration=0, all | `21 0a 00 00 00 00 00 00` | status stage |
| `SET_PROTOCOL` boot (0) | `21 0b 00 00 00 00 00 00` | status stage |
| `GET_PROTOCOL` | `a1 03 00 00 00 00 01 00` | 1 байт (0/1) |
| `GET_REPORT` Input, len 4 | `a1 01 00 01 00 00 04 00` | 4 байта input |
| `SET_REPORT` Feature ID=2, len 4 | `21 09 02 03 00 00 04 00` | 4 байта данных, затем status |
| `GET_IDLE` Report ID 0 | `a1 02 00 00 00 00 01 00` | 1 байт duration |

В `usbmon` ищите строки `s` (setup) и статусы:

- `0` — успех;
- `-32` (`EPIPE`) — STALL от устройства (неизвестный запрос/отчёт);
- `-71` (`EPROTO`) — ошибка линии/CRC/bitstuff или таймаут EP0;
- `-110` (`ETIMEDOUT`) — устройство не ответило;
- NAK на interrupt IN — норма, данных нет;
- `-115` (`EINPROGRESS`) в строке `S` — норма для submit.

В Wireshark удобно фильтровать `usb.bmRequestType == 0x21`, `usb.setup.bRequest == 0x09`,
`usb.endpoint_address == 0x81`, `usb.transfer_type == 0x03` и смотреть поле `URB status`.

## 5. Чек-лист диагностики

- [ ] `lsusb` видит устройство; `dmesg` не содержит ошибок `usb`/`hid` при подключении.
- [ ] `lsusb -v -d VID:PID`: `bMaxPacketSize0`, `wTotalLength`, `wDescriptorLength`, endpoint'ы корректны.
- [ ] `bInterfaceClass=0x03`; `usbhid`/`hid-generic` привязаны; `/dev/hidrawN` создан.
- [ ] Права доступа настроены (hidraw и/или usbfs); нет `Permission denied`.
- [ ] Report descriptor разбирается `hid-decode`/`hidrd-convert` без ошибок.
- [ ] Размер отчёта в прошивке, дескрипторе и host-утилите совпадает; Report ID учтён.
- [ ] `usbmon`: enumeration проходит без STALL; `SET_IDLE`/`SET_PROTOCOL` — по возможностям.
- [ ] Input-отчёты приходят (или NAK при отсутствии данных); feature/output работают.
- [ ] Для libusb: драйвер отсоединяется и возвращается, нет конфликта с hidraw.
- [ ] Собран дамп (`lsusb -v`, `dmesg`, `usbmon`, `hid-recorder`) для отчёта/эскалации.

## 6. Источники

- Документация ядра Linux: `Documentation/usb`, `Documentation/hid`, `hidraw`, `usbmon`, `usbhid`, `dmesg`, `usbutils`.
- USB 2.0/3.x, USB HID 1.11/1.12, USB HID Usage Tables.
- Документация libusb 1.0, hidapi, hid-tools, usbhid-dump.
- Datasheet и errata конкретных MCU (AT89C5131, C8051F320/321, AT90USB, ATmega32U4, STM32, RP2040, ATmega328PB); официальные app notes MCU.
- Документация V-USB (Objective Development); схемы Arduino Nano v3.0, Arduino Leonardo, Pro Micro 5V/16MHz и 3.3V/8MHz, Teensy 2.0; datasheet CH340/FT232/CP210x; документация Caterina.
- udev/systemd (`udevadm`).
- Смежные файлы: [`linux-host.md`](linux-host.md), [`hid-requests.md`](hid-requests.md),
  [`hid-descriptors.md`](hid-descriptors.md), [`report-descriptor.md`](report-descriptor.md),
  [`firmware-mcu.md`](firmware-mcu.md), [`arduino-nano-v3.md`](arduino-nano-v3.md),
  [`atmega32u4.md`](atmega32u4.md), [`end-to-end.md`](end-to-end.md).
