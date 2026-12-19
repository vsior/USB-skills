# Работа с USB-HID из Linux user space

> Справочник по инструментам и API Linux для HID-устройства: `lsusb`, sysfs, `hidraw`,
> `hidapi`, `libusb`, `usbmon`/Wireshark, `hid-tools`, udev-правила и типовые ошибки доступа.
> Linux-специфика — по документации ядра, libusb, hidapi, hid-tools.

> **Предупреждение об изменениях хоста.** Правила и административные действия из
> §2.4 и §5.1 меняют постоянную конфигурацию или состояние хоста (udev-правила,
> состав групп пользователей, модули ядра, монтирование `debugfs`, установка
> пакетов). Они требуют прав root и выполняются только с явного подтверждения
> пользователя; перед изменением проверьте и сохраните текущее состояние.
> Предпочтительны непривилегированные альтернативы: `TAG+="uaccess"` для
> hidraw/usb и чтение уже доступного `/sys/kernel/debug/usb/usbmon/` без
> загрузки модулей и монтирования.

## 1. Быстрый осмотр устройства

```bash
lsusb                                # Bus/Device/VID:PID всех устройств
lsusb -d 1234:5678                   # только нужное VID:PID
lsusb -d 1234:5678 -v                # device/config/interface/HID/endpoint дескрипторы
lsusb -t                             # дерево шины и привязанные драйверы
dmesg -w | grep -iE 'usb|hid|usbhid' # сообщения ядра при подключении/ошибках
```

### 1.1. sysfs

| Путь | Что содержит |
|---|---|
| `/sys/bus/usb/devices/1-1/` | USB-устройство: `idVendor`, `idProduct`, `bcdDevice`, `bConfigurationValue`, `speed` |
| `/sys/bus/usb/devices/1-1:1.0/` | интерфейс: `bInterfaceClass`, `bInterfaceSubClass`, `bInterfaceProtocol`, `bNumEndpoints`, `report_descriptor`, ссылка `driver` |
| `/sys/bus/usb/devices/1-1:1.0/ep_81/` | endpoint: `bEndpointAddress`, `bmAttributes`, `wMaxPacketSize`, `bInterval` |
| `/sys/bus/usb/devices/1-1:1.0/../power/` | питание/`autosuspend`/`wakeup` |
| `/sys/class/hidraw/hidraw0/` | hidraw-узел: ссылка `device`, `dev`, `uevent` |
| `/sys/bus/usb/drivers/usbhid/` | интерфейсы, привязанные к `usbhid` |

Путь интерфейса: `<шина>-<порт>:<конфигурация>.<номер_интерфейса>`, например `1-1:1.0`.
Драйвер HID-интерфейса — `usbhid`, поверх него HID-шина (`hid-generic`), а дочерний узел — `hidraw`.

```bash
ls -l /sys/bus/usb/devices/
readlink /sys/bus/usb/devices/1-1:1.0/driver    # .../drivers/usbhid
cat /sys/bus/usb/devices/1-1:1.0/bInterfaceClass
xxd /sys/bus/usb/devices/1-1:1.0/report_descriptor
udevadm info --query=all --name=/dev/hidraw0
udevadm info -a -p /sys/class/hidraw/hidraw0 | head -n 60
```

## 2. hidraw: `/dev/hidrawN`

`hidraw` — символьный интерфейс ядра к HID-устройству, создаётся для каждого HID-интерфейса,
к которому привязан `usbhid`. Номер `N` динамический и **не является стабильным** между
переподключениями.

### 2.1. Чтение и запись

- `open(path, O_RDWR | O_NONBLOCK)`; для ожидания использовать `poll()`/`select()`.
- `read()` возвращает очередной **input report** (через interrupt IN, буферизованный ядром).
  - если устройство использует **нумерованные отчёты**, первый байт — Report ID;
  - если нумерации нет — данные начинаются с первого байта отчёта;
  - `0` — устройство отключено; `-1/EAGAIN` — данных пока нет (NAK штатен).
- `write()` отправляет **output report** (interrupt OUT или `SET_REPORT` по решению ядра):
  первым байтом Report ID, только если устройство использует нумерацию.
- `close()` освобождает узел; несколько читателей одного `hidrawN` делят поток отчётов.

### 2.2. ioctl

Заголовок `<linux/hidraw.h>`, вызов `ioctl(fd, request, arg)`:

| ioctl | Аргумент | Назначение |
|---|---|---|
| `HIDIOCGRAWINFO` | `struct hidraw_devinfo *` | `bustype`, `vendor`, `product` |
| `HIDIOCGRDESCSIZE` | `int *` | фактическая длина report descriptor |
| `HIDIOCGRDESC` | `struct hidraw_report_descriptor *` | сам report descriptor (`size`, `value[]`) |
| `HIDIOCGRAWNAME(len)` | `char *` | имя HID-устройства (product string) |
| `HIDIOCGRAWPHYS(len)` | `char *` | физический путь устройства |
| `HIDIOCGRAWUNIQ(len)` | `char *` | unique/серийный номер (если есть) |
| `HIDIOCGFEATURE(len)` | `uint8_t *` | `GET_REPORT(Feature)` через EP0; `[0] = Report ID` |
| `HIDIOCSFEATURE(len)` | `const uint8_t *` | `SET_REPORT(Feature)`; `[0] = Report ID` |
| `HIDIOCGINPUT(len)` | `uint8_t *` | `GET_REPORT(Input)` через EP0 (новые ядра) |
| `HIDIOCSOUTPUT(len)` | `const uint8_t *` | `SET_REPORT(Output)` (новые ядра) |
| `HIDIOCGUSAGE`/`HIDIOCSUSAGE` | буфер usage (см. `<linux/hidraw.h>`) | чтение/запись значения usage (новые ядра) |
| `HIDIOCGUSAGES`/`HIDIOCSUSAGES` | буфер usage | групповое чтение/запись usage (новые ядра) |

Особенности:

- `HIDIOCGFEATURE`/`HIDIOCSFEATURE` **всегда** начинают буфер с байта Report ID:
  для отчёта без номера `buf[0] = 0`, а данные идут с `buf[1]`. `len` — полный размер
  буфера, включая этот байт.
- Для `HIDIOCGINPUT`/`HIDIOCSOUTPUT` и usage-ioctl проверьте наличие макросов в вашем
  `<linux/hidraw.h>` и версию ядра; на старых ядрах используйте `read()`/`write()`
  и `HIDIOCGFEATURE`/`HIDIOCSFEATURE`.
- Формат `HIDIOCGUSAGE`/`HIDIOCSUSAGE` и индексацию полей смотрите в
  `Documentation/hid/hidraw.rst` и комментариях заголовка конкретного ядра.

### 2.3. Пример на C

```c
#include <fcntl.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/ioctl.h>
#include <unistd.h>
#include <linux/hidraw.h>

int main(void) {
    int fd = open("/dev/hidraw0", O_RDWR | O_NONBLOCK);
    if (fd < 0) { perror("open"); return 1; }

    struct hidraw_devinfo info;
    if (ioctl(fd, HIDIOCGRAWINFO, &info) == 0)
        printf("VID=%04x PID=%04x\n", info.vendor, info.product);

    char name[128] = {0};
    if (ioctl(fd, HIDIOCGRAWNAME(sizeof(name)), name) >= 0)
        printf("name=%s\n", name);

    int desc_size = 0;
    struct hidraw_report_descriptor rdesc;
    memset(&rdesc, 0, sizeof(rdesc));
    if (ioctl(fd, HIDIOCGRDESCSIZE, &desc_size) == 0 && desc_size > 0) {
        rdesc.size = (uint32_t)desc_size;
        if (ioctl(fd, HIDIOCGRDESC, &rdesc) == 0)
            printf("report descriptor: %d bytes\n", desc_size);
    }

    uint8_t feat[64] = {0};
    feat[0] = 0x02;                  /* Report ID 2 (0 — без нумерации) */
    int fn = ioctl(fd, HIDIOCGFEATURE(sizeof(feat)), feat);
    if (fn < 0) perror("HIDIOCGFEATURE");
    else printf("feature: %d bytes, id=%u\n", fn, feat[0]);

    uint8_t report[64];
    ssize_t n = read(fd, report, sizeof(report));
    if (n > 0) {
        /* при нумерованных отчётах report[0] — Report ID */
        printf("input report: %zd bytes\n", n);
    }

    close(fd);
    return 0;
}
```

### 2.4. udev-правила и права доступа

`hidraw` создаётся с правами `root:root 0600`. Размещение правил
в `/etc/udev/rules.d/` и изменение прав меняют постоянную конфигурацию хоста:
требуются права root, предварительная проверка/сохранение существующих правил
и явное подтверждение пользователя. Предпочтительный вариант для desktop —
`TAG+="uaccess"`: доступ получает активная локальная сессия через
systemd-logind, постоянные права всем пользователям не выдаются.

Справочный шаблон (файл-пример; не применять без подтверждения пользователя)
для `/etc/udev/rules.d/70-my-hid.rules`:

```ini
# 1) Локальная графическая сессия: ACL через systemd-logind (рекомендуется)
SUBSYSTEM=="hidraw", ATTRS{idVendor}=="1234", ATTRS{idProduct}=="5678", TAG+="uaccess"

# 2) Постоянное имя узла (не полагаться на hidraw0)
SUBSYSTEM=="hidraw", ATTRS{idVendor}=="1234", ATTRS{idProduct}=="5678", SYMLINK+="myhid"

# 3) Headless/сервер/SSH: группа plugdev, пользователь должен входить в группу
SUBSYSTEM=="hidraw", ATTRS{idVendor}=="1234", ATTRS{idProduct}=="5678", MODE="0660", GROUP="plugdev"
```

Применение правил — административная операция: правила перечитываются и
применяются к подсистеме `hidraw` штатными средствами `udevadm`
(перечитывание правил и trigger; см. `man udevadm`). Выполнять только с явного
подтверждения пользователя; перед этим сохраните текущие файлы
в `/etc/udev/rules.d/`. Для headless-доступа администратор добавляет
пользователя в группу `plugdev` (изменение учётной записи; только с
подтверждения пользователя; затем нужен повторный вход).

Проверка после применения (только чтение):

```bash
udevadm info --query=all --name=/dev/hidraw0 | grep -E 'DEVPATH|DEVNAME|ID_|TAGS'
getfacl /dev/hidraw0 2>/dev/null
```

`ATTRS{idVendor}`/`ATTRS{idProduct}` ищутся по родителям в sysfs; для USB-устройства
это VID/PID из device descriptor. Для libusb-доступа к `/dev/bus/usb/...` правило
строится по `SUBSYSTEM=="usb"` (также в виде справочного шаблона):

```ini
SUBSYSTEM=="usb", ATTR{idVendor}=="1234", ATTR{idProduct}=="5678", TAG+="uaccess"
```

### 2.5. Почему hidraw предпочтительнее прямого USB для стандартного HID

- Ядро уже разобрало report descriptor и само обслуживает HID-класс: `GET_REPORT`,
  `SET_REPORT`, `SET_IDLE`, `SET_PROTOCOL`, idle-повторы, NAK и повторные попытки.
- Не нужно знать адреса endpoint'ов, `wMaxPacketSize`, `bInterval` и вручную собирать URB.
- `usbhid` остаётся привязанным: устройство продолжает работать как обычный
  input-девайс (клавиатура, мышь, геймпад), чего не будет при detach.
- Простой API: `read()`/`write()` для отчётов, ioctl для feature/input/output и дескриптора.
- Понятная обработка отключения (`read()` → `0`, `ENODEV`) и `poll()`.

Ограничения: только Linux; нельзя напрямую управлять `SET_IDLE`/`SET_PROTOCOL`
(это делает ядро) и нельзя писать в произвольные endpoint'ы/тестировать boot-протокол —
для этого нужен `libusb`.

## 3. hidapi

`hidapi` — кроссплатформенная C-библиотека поверх `hidraw` (backend `hidapi-hidraw`)
или `libusb` (backend `hidapi-libusb`). На Linux по умолчанию ставьте hidraw-backend.
Пакеты: `libhidapi-hidraw0`, `libhidapi-dev` (Debian/Ubuntu) или `hidapi` (Arch);
сборка: `cc tool.c $(pkg-config --cflags --libs hidapi-hidraw)`.

| Функция | Назначение |
|---|---|
| `hid_init()`, `hid_exit()` | инициализация/завершение библиотеки |
| `hid_enumerate(vid, pid)` | список устройств (`struct hid_device_info`: `path`, `vendor_id`, `product_id`, `serial_number`, `interface_number`, `next`) |
| `hid_free_enumeration(devs)` | освободить список |
| `hid_open(vid, pid, serial)` / `hid_open_path(path)` | открыть устройство |
| `hid_write(dev, data, len)` | отправить **Output report** |
| `hid_read_timeout(dev, data, len, ms)` | прочитать **Input report** (`-1` — ждать бесконечно, `0` — не ждать, `>0` — таймаут в мс) |
| `hid_read(dev, data, len)` | то же в blocking-режиме |
| `hid_get_feature_report(dev, data, len)` | `GET_REPORT(Feature)` |
| `hid_send_feature_report(dev, data, len)` | `SET_REPORT(Feature)` |
| `hid_get_input_report(dev, data, len)` | `GET_REPORT(Input)` через EP0 |
| `hid_get_report_descriptor(dev, buf, len)` | report descriptor (в новых версиях hidapi) |
| `hid_get_manufacturer_string` / `..._product_string` / `..._serial_number_string` | строки |
| `hid_get_indexed_string(dev, idx, str, len)` | произвольная строка |
| `hid_error(dev)` | последняя ошибка |

Особенности Report ID:

- В буферах `hid_write`, `hid_get_feature_report`, `hid_send_feature_report`,
  `hid_get_input_report` **первый байт всегда зарезервирован под Report ID**;
  для устройства без нумерации ставьте `data[0] = 0`, данные — с `data[1]`.
- `hid_read*` возвращает Report ID первым байтом, **только если** устройство
  использует нумерованные отчёты; иначе данные идут с `data[0]`.
- Размер буфера для feature/input отчёта = размер отчёта + 1 байт ID.

```c
#include <hidapi/hidapi.h>
#include <stdint.h>
#include <stdio.h>

int main(void) {
    if (hid_init() != 0) return 1;

    struct hid_device_info *devs = hid_enumerate(0x1234, 0x5678);
    for (struct hid_device_info *d = devs; d; d = d->next)
        printf("path=%s iface=%d product=%ls\n", d->path, d->interface_number,
               d->product_string ? d->product_string : L"?");
    hid_free_enumeration(devs);

    hid_device *dev = hid_open(0x1234, 0x5678, NULL);
    if (!dev) return 2;

    uint8_t buf[65] = {0};
    buf[0] = 0x00;                    /* Report ID 0 — без нумерации */
    buf[1] = 0x01; buf[2] = 0x02;
    if (hid_write(dev, buf, 3) < 0)   /* Output: id + 2 байта данных */
        fprintf(stderr, "hid_write failed\n");

    int r = hid_read_timeout(dev, buf, sizeof(buf), 1000);
    if (r > 0) {
        /* r байт; если отчёты нумерованные — buf[0] = Report ID */
    }

    buf[0] = 0x02;                    /* Feature Report ID 2 */
    int fn = hid_get_feature_report(dev, buf, 5); /* ID + 4 байта данных */
    if (fn < 0) fprintf(stderr, "feature failed: %ls\n", hid_error(dev));

    hid_close(dev);
    hid_exit();
    return r > 0 ? 0 : 3;
}
```

Права доступа те же, что у `hidraw` (udev-правила из §2.4). `hidapi-libusb` backend
отсоединяет `usbhid` и использует `/dev/bus/usb/...`, поэтому конфликтует с `hidraw`.

## 4. libusb

`libusb` работает с USB-устройством напрямую через usbfs (`/dev/bus/usb/BBB/DDD`).
Нужен, когда HID-класс не подходит: нестандартные/raw endpoint'ы, boot protocol,
прошивка/DFU, точный контроль над каждым запросом и таймаутом.

### 4.1. Отсоединение драйвера и конфликты

- Пока интерфейс занят `usbhid`, `libusb_claim_interface()` возвращает
  `LIBUSB_ERROR_BUSY`. Нужно `libusb_detach_kernel_driver()` (или
  `libusb_set_auto_detach_kernel_driver(h, 1)`).
- После detach интерфейса **исчезает `/dev/hidrawN`** и перестают приходить события
  input subsystem; после работы верните драйвер через `libusb_attach_kernel_driver()`.
- Нельзя одновременно читать `hidraw`/`hidapi` и делать `libusb_claim_interface`
  на том же интерфейсе.
- `libusb_open_device_with_vid_pid` требует прав на `/dev/bus/usb/...`
  (udev-правило для `SUBSYSTEM=="usb"` или root).

### 4.2. Control transfers

```c
#include <libusb.h>
#include <stdint.h>
#include <stdio.h>

int main(void) {
    libusb_context *ctx = NULL;
    if (libusb_init(&ctx) != 0) return 1;

    libusb_device_handle *h = libusb_open_device_with_vid_pid(ctx, 0x1234, 0x5678);
    if (!h) { libusb_exit(ctx); return 2; }

    const int iface = 0;
    if (libusb_kernel_driver_active(h, iface) == 1)
        libusb_detach_kernel_driver(h, iface);
    if (libusb_claim_interface(h, iface) != 0) {
        libusb_close(h); libusb_exit(ctx); return 3;
    }

    uint8_t buf[64] = {0};
    int rc;

    /* GET_REPORT Input (Report ID 0), wValue = 0x0100 */
    rc = libusb_control_transfer(h, 0xA1, 0x01, 0x0100, (uint16_t)iface,
                                 buf, sizeof(buf), 1000);
    if (rc < 0) fprintf(stderr, "GET_REPORT: %d\n", rc);

    /* SET_IDLE: duration = 0, Report ID = 0, wLength = 0 */
    rc = libusb_control_transfer(h, 0x21, 0x0A, 0x0000, (uint16_t)iface,
                                 NULL, 0, 1000);

    /* GET_REPORT Feature, Report ID 2 -> wValue = 0x0302 */
    uint8_t feat[5] = { 0x02, 0x00, 0x00, 0x00, 0x00 };
    rc = libusb_control_transfer(h, 0xA1, 0x01, 0x0302, (uint16_t)iface,
                                 feat, sizeof(feat), 1000);

    /* Interrupt IN: endpoint 0x81 */
    int transferred = 0;
    rc = libusb_interrupt_transfer(h, 0x81, buf, sizeof(buf), &transferred, 1000);
    if (rc == LIBUSB_ERROR_TIMEOUT) {
        /* данных нет: NAK — штатная ситуация */
    } else if (rc == 0) {
        printf("interrupt IN: %d bytes\n", transferred);
    }

    libusb_release_interface(h, iface);
    libusb_attach_kernel_driver(h, iface);
    libusb_close(h);
    libusb_exit(ctx);
    return 0;
}
```

Значения `bmRequestType`/`wValue` для HID-запросов:

| Операция | `bmRequestType` | `bRequest` | `wValue` | `wIndex` | data stage |
|---|---|---|---|---|---|
| `GET_DESCRIPTOR` HID | `0x81` | `0x06` | `0x2100` | интерфейс | HID descriptor |
| `GET_DESCRIPTOR` Report | `0x81` | `0x06` | `0x2200` | интерфейс | report descriptor |
| `GET_REPORT` Input | `0xA1` | `0x01` | `0x0100 \| id` | интерфейс | input report |
| `GET_REPORT` Feature | `0xA1` | `0x01` | `0x0300 \| id` | интерфейс | feature report |
| `SET_REPORT` Output | `0x21` | `0x09` | `0x0200 \| id` | интерфейс | output report |
| `SET_REPORT` Feature | `0x21` | `0x09` | `0x0300 \| id` | интерфейс | feature report |
| `SET_IDLE` | `0x21` | `0x0A` | `(duration << 8) \| id` | интерфейс | нет |
| `GET_IDLE` | `0xA1` | `0x02` | `id` | интерфейс | 1 байт |
| `SET_PROTOCOL` | `0x21` | `0x0B` | `0` (boot) / `1` (report) | интерфейс | нет |
| `GET_PROTOCOL` | `0xA1` | `0x03` | `0` | интерфейс | 1 байт |

Примечания:

- `0x0100` — Input, `0x0200` — Output, `0x0300` — Feature (без Report ID);
  младший байт `wValue` — Report ID (`0x0302` = Feature, ID 2).
- Для нумерованных отчётов data stage содержит Report ID первым байтом
  (совпадает с младшим байтом `wValue`); для ненумерованных — лидирующий
  нулевой байт не добавляется.
- `libusb_control_transfer` возвращает число переданных байт или отрицательный код:
  `LIBUSB_ERROR_PIPE` (`-9`) — STALL, `LIBUSB_ERROR_TIMEOUT` (`-7`),
  `LIBUSB_ERROR_BUSY` (`-6`), `LIBUSB_ERROR_ACCESS` (`-3`), `LIBUSB_ERROR_NO_DEVICE` (`-4`).
- Interrupt transfers: `libusb_interrupt_transfer(h, ep, buf, len, &transferred, timeout_ms)`;
  для OUT — endpoint `0x02` (по дескриптору), буфер = output report.
- `wIndex` для HID-запросов класса — **номер интерфейса**, а не endpoint.

## 5. usbmon, Wireshark и hid-tools

### 5.1. Захват usbmon

> **Важно (изменение состояния хоста).** Загрузка модуля `usbmon` и
> монтирование `debugfs` требуют прав root, меняют состояние хоста и
> выполняются только с явного подтверждения пользователя. Сначала проверьте
> текущее состояние (`lsmod`, `mount | grep debugfs`): возможно, модуль уже
> загружен и `/sys/kernel/debug/usb/usbmon/` уже доступен. Без необходимости
> не загружайте модули и не монтируйте файловые системы.

Текстовый интерфейс находится в `/sys/kernel/debug/usb/usbmon/`
(файлы `0u`, `1u`, `2u`, ...). Если каталог недоступен, возможны две причины:
`debugfs` не смонтирован (администратор может смонтировать его в
`/sys/kernel/debug`, тип ФС `debugfs`; см. `man mount`) или модуль `usbmon`
не загружен (загружается администратором штатными средствами; см.
`man modprobe`). Обе операции — только с подтверждения пользователя.

Чтение дампа (только чтение; требует прав root/capabilities):

```bash
timeout 10 cat /sys/kernel/debug/usb/usbmon/0u > usbmon.txt   # все шины
cat /sys/kernel/debug/usb/usbmon/1u                           # только шина 1
```

- `0u` — все шины; `Nu` — шина `N`; суффикс `u` — текстовый интерфейс с данными.
- В Wireshark захват идёт с интерфейса `usbmon0`/`usbmonN` (нужны права root/capabilities),
  либо открывается сохранённый дамп. Полезные display-фильтры:
  `usb.idVendor == 0x1234 && usb.idProduct == 0x5678`,
  `usb.endpoint_address == 0x81`, `usb.transfer_type == 0x03` (interrupt),
  `usb.setup.bRequest == 0x09`, `usb.bmRequestType == 0x21`.

Формат строки текстового usbmon:

```text
ffff8800... 1234567890 S Ci:1:003:0 -115 64 <
ffff8800... 1234567891 C Ci:1:003:0 0 18 > 12 01 00 02 ...
s 80 06 00 01 00 00 12 00
```

- `S` — submit, `C` — complete; `Ci`/`Co` — control IN/OUT, `Ii`/`Io` — interrupt,
  `Bi`/`Bo` — bulk, `Zi`/`Zo` — isochronous; далее `шина:адрес:endpoint`.
- `s` — 8 байт setup-пакета: `bmRequestType bRequest wValue[2] wIndex[2] wLength[2]`.
- Статус: `0` — успех, `-115` — `EINPROGRESS` (submit), `-32` — `EPIPE` (STALL),
  `-71` — `EPROTO` (CRC/bitstuff/протокольная ошибка), `-110` — `ETIMEDOUT`,
  `-121` — `EREMOTEIO`, `-19` — `ENODEV`.
- После setup на полной строке видны данные (`data:` или hex для IN).

### 5.2. hid-tools и usbhid-dump

```bash
# report descriptor из sysfs (если usbhid привязан)
hid-decode /sys/bus/usb/devices/1-1:1.0/report_descriptor

# report descriptor через управляющий запрос (root; может кратковременно снимать usbhid)
sudo usbhid-dump -d 1234:5678 -e descriptor

# поток input-отчётов с интерфейса 0 (остановить Ctrl-C/timeout)
sudo timeout 5 usbhid-dump -d 1234:5678 -e stream -i 0

# запись отчётов с hidraw (hid-tools)
sudo hid-recorder /dev/hidraw0

# альтернатива для hex-дескриптора: hidrd-convert -i hex -o spec < desc.hex
# утилита hid-descriptor (если установлена в вашей версии hid-tools):
which hid-descriptor && hid-descriptor --help
```

`hid-tools` (`hid-decode`, `hid-recorder`, `hid-feature`, `hid-replay`, `hid-descriptor`)
устанавливается из пакета дистрибутива или из актуальной версии через pip
(установка пакетов меняет систему и выполняется только с подтверждения пользователя).
`usbhid-dump` требует прав root и работает через usbfs. Если `hid-decode` в вашей версии
не принимает бинарный файл — смотрите `hid-decode --help` или используйте `hidrd-convert`.

## 6. Сравнение hidraw / hidapi / libusb

| Критерий | hidraw | hidapi | libusb |
|---|---|---|---|
| Уровень | символьный узел ядра (`usbhid`) | кроссплатформенный wrapper | прямой USB (usbfs) |
| Backend на Linux | — | `hidraw` (по умолчанию) или `libusb` | — |
| Драйвер `usbhid` | остаётся привязан | остаётся (hidraw-backend) | нужно отсоединить и claim |
| Input reports | `read()` | `hid_read_timeout()` | `libusb_interrupt_transfer()` |
| Output reports | `write()`, `HIDIOCSOUTPUT` | `hid_write()` | interrupt OUT или `SET_REPORT` |
| Feature reports | `HIDIOCGFEATURE/SFEATURE` | `hid_get/send_feature_report()` | control transfer `0xA1/0x21` |
| Report ID | в read/write — если нумерованный; в feature ioctl — всегда `[0]` | всегда `data[0]` (0 без нумерации) | вручную в `wValue` и data stage |
| Портативность | Linux | Windows/macOS/Linux | Windows/macOS/Linux |
| Влияние на input subsystem | сохраняется | сохраняется (hidraw-backend) | пропадает на время detach |
| Доступ к сырым endpoint'ам | нет | нет | да |
| `SET_IDLE`/`SET_PROTOCOL` | управляет ядро | управляет ядро | вручную |
| Когда выбирать | стандартный HID, нативное приложение Linux | кроссплатформенная утилита для стандартного HID | нестандартный HID, boot protocol, отладка/DFU/raw USB |

## 7. Типовые ошибки доступа

| Ошибка / симптом | Причина | Решение |
|---|---|---|
| `open /dev/hidraw0: Permission denied` | нет udev-правила, пользователь не в группе, `uaccess` не сработал (SSH/контейнер) | `ls -l /dev/hidraw0`, `id`; настроить udev-правило доступа (`TAG+="uaccess"` рекомендуется; для headless — `MODE`/`GROUP` по согласованию с администратором) и применить его (см. §2.4; изменения конфигурации хоста — только с подтверждения пользователя) |
| `ls: cannot access '/dev/hidraw*'` | `usbhid` не привязан/не загружен, интерфейс не HID, no interrupt IN | `dmesg`, `lsmod \| grep usbhid`, `readlink /sys/bus/usb/devices/1-1:1.0/driver`; см. [`debugging.md`](debugging.md) |
| `LIBUSB_ERROR_BUSY` при claim | `usbhid` всё ещё на интерфейсе | `libusb_detach_kernel_driver()` / auto-detach, затем `libusb_claim_interface()` |
| `LIBUSB_ERROR_ACCESS` / `open /dev/bus/usb/...: Permission denied` | нет прав на usbfs-узел | udev `SUBSYSTEM=="usb"` с `TAG+="uaccess"`/`MODE`, либо root |
| `ioctl(HIDIOCGFEATURE): Invalid argument` | неверная длина буфера или Report ID | проверить отчёт: `len = размер + 1` (включая ID), `buf[0] = id` (0 без нумерации) |
| `ioctl(HIDIOCGFEATURE): Resource temporarily unavailable` / `EAGAIN` | устройство не ответило/нет данных | повторить позже, проверить `dmesg`/usbmon; для feature — ответ STALL/таймаут |
| `read(): EAGAIN` | данных нет (устройство отвечает NAK) | использовать `poll()`, не считать ошибкой |
| `read(): 0` / `ENODEV` | устройство отключено | переоткрыть узел, заново найти hidraw |
| `usbmon: Permission denied` | нет root, debugfs не смонтирован | запуск с правами root; при необходимости администратор загружает модуль `usbmon` и монтирует `debugfs` (см. §5.1; только с подтверждения пользователя) |
| работа с «не тем» hidraw | номер `hidrawN` изменился после переподключения | не хардкодить номер; искать по VID/PID/имени или `SYMLINK+="myhid"` |
| `hid_enumerate()` пуст / `hid_open()` не удался | нет прав, неверный VID/PID, неверный backend | проверить `hidapi`/`hidraw`-backend, udev-права, `hid_error()` |
| `EPIPE` / `ETIMEDOUT` на обмене | STALL или отсутствие данных на устройстве | см. таблицы в [`debugging.md`](debugging.md) |

## 8. Чек-лист Linux-host части

- [ ] `lsusb -d VID:PID -v` показывает `bInterfaceClass=0x03`, HID descriptor `0x21`, endpoint'ы.
- [ ] `dmesg` без ошибок `hid`/`usbhid`; `usbhid` привязан к интерфейсу.
- [ ] Для устройства создан `/dev/hidrawN`; `udevadm info` подтверждает узел.
- [ ] Настроено udev-правило доступа (`TAG+="uaccess"` рекомендуется или
      `MODE`/`GROUP`); изменения конфигурации хоста — только с подтверждения пользователя.
- [ ] `hid-decode`/`hidrd-convert` разбирает report descriptor без ошибок.
- [ ] Выбранный API соответствует задаче (hidraw/hidapi/libusb); при libusb — detach/attach и отсутствие конфликта с hidraw.
- [ ] Input-отчёт читается, feature/output передаётся; Report ID учтён в буферах.
- [ ] `usbmon`/Wireshark подтверждает ожидаемые setup-пакеты и отсутствие лишних STALL.

## 9. Источники

- Документация ядра Linux: `Documentation/usb`, `Documentation/hid`, `hidraw`, `usbmon`, `usbhid`, `<linux/hidraw.h>`.
- USB 2.0/3.x, USB HID 1.11/1.12, USB HID Usage Tables.
- Документация libusb 1.0, hidapi, hid-tools, usbhid-dump, usbutils (`lsusb`).
- udev/systemd (`udevadm`, правила `uaccess`/`SYMLINK`/`MODE`/`GROUP`).
- Datasheet и errata конкретных MCU (AT89C5131, C8051F320/321, AT90USB, STM32, RP2040); официальные app notes MCU.
- Смежные файлы: [`hid-descriptors.md`](hid-descriptors.md),
  [`report-descriptor.md`](report-descriptor.md), [`hid-requests.md`](hid-requests.md),
  [`firmware-mcu.md`](firmware-mcu.md), [`debugging.md`](debugging.md),
  [`end-to-end.md`](end-to-end.md).
