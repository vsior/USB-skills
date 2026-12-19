# HID Report Descriptor

> Справочник по формату и разбору report descriptor: items, Global/Local/Main,
> размеры полей, Unit, Collection, примеры и инструменты проверки.

## 1. Назначение

Report descriptor описывает структуру данных, которыми HID-устройство обменивается
с хостом через interrupt endpoints и control-запросы `GET_REPORT`/`SET_REPORT`.
Он передаётся отдельно от configuration descriptor по `GET_DESCRIPTOR`
(`wValue=0x2200`, `wIndex=номер интерфейса`), а его длина указывается в
HID-дескрипторе (`wDescriptorLength`).

Основные понятия:

- **Input report** — устройство → хост (interrupt IN или `GET_REPORT`);
- **Output report** — хост → устройство (interrupt OUT или `SET_REPORT`);
- **Feature report** — управляющие данные через `GET_REPORT`/`SET_REPORT`;
- **Report ID** — необязательный первый байт каждого отчёта, если ID используется.

## 2. Формат item'а

Короткий item состоит из однобайтного префикса и 0/1/2/4 байт данных:

```text
бит:   7   6   5   4 | 3   2 | 1   0
     bTag (функция) | bType | bSize
```

- `bType`: `00` — Main, `01` — Global, `10` — Local;
- `bSize`: `00` — 0 байт, `01` — 1 байт, `10` — 2 байта, `11` — 4 байта;
- префикс = `(bTag << 4) | (bType << 2) | size_code`.

Длинный item начинается с префикса `0xFE`, далее `bDataSize` (1 байт), затем
`bLongItemTag` (1 байт) и данные. На практике для HID-устройств почти не нужен.

Правило кодирования данных:

- данные little-endian;
- Logical/Physical Min/Max — **знаковые** значения: `0xFF` в 1 байте — это `-1`,
  а `255` требует 2 байт (`26 FF 00` для Logical Maximum `0xFF 0x00`);
- Usage Page — 16-битное значение (`0x06 00 FF` для `0xFF00`).

## 3. Main items

| Item | Префикс (size=1) | Назначение |
|---|---|---|
| `Input` | `0x81` | Поля input-отчёта |
| `Output` | `0x91` | Поля output-отчёта |
| `Feature` | `0xB1` | Поля feature-отчёта |
| `Collection` | `0xA1` | Открыть группу; данные — тип коллекции |
| `End Collection` | `0xC0` | Закрыть последнюю группу |

Флаги данных для `Input`/`Output`/`Feature`:

| Бит | Флаг (0 → 1) | Значение |
|---|---|---|
| 0 | Data → Constant | Constant — константа/заполнитель, не данные |
| 1 | Array → Variable | Array — массив индексов, Variable — битовые поля |
| 2 | Absolute → Relative | Relative — приращение (мышь), Absolute — абсолют (джойстик) |
| 3 | No Wrap → Wrap | Переход через границу диапазона |
| 4 | Linear → Non-linear | Нелинейная зависимость |
| 5 | Preferred State → No Preferred State | Нет предпочтительного состояния |
| 6 | No Null Position → Null State | Нулевое состояние допустимо |
| 7 | Non-volatile → Volatile | Для Output/Feature: устройство меняет само |
| 8 | Bit Field → Buffered Bytes | Только для Output/Feature; Report Size = 8 |

Типичные значения:

- `0x02` — `Data, Var, Abs` (оси, счётчики);
- `0x06` — `Data, Var, Rel` (мышь);
- `0x00` — `Data, Array, Abs` (массив usage ID, клавиатура);
- `0x01` — `Constant, Array, Abs` (padding);
- `0x03` — `Constant, Var, Abs` (неиспользуемые биты).

Тип коллекции (данные `Collection`):

| Значение | Коллекция | Назначение |
|---|---|---|
| `0x00` | Physical | Геометрическая точка/ось (например, координаты мыши) |
| `0x01` | Application | Функциональное устройство верхнего уровня (обязательна) |
| `0x02` | Logical | Логическая группа связанных полей |
| `0x03–0x7F` | Reserved | — |
| `0x80–0xFF` | Vendor-defined | Собственные группы |

Правило: всё описание отчётов должно находиться внутри `Collection (Application)`,
открытой в начале и закрытой `End Collection` в конце.

## 4. Global items

Действуют от момента появления до следующего Global item (или `Pop`).

| Item | Тег | Префикс (size=1) | Назначение |
|---|---|---|---|
| `Usage Page` | `0x0` | `0x05` | Верхний уровень Usage (16 бит) |
| `Logical Minimum` | `0x1` | `0x15` | Минимум в логических единицах |
| `Logical Maximum` | `0x2` | `0x25` | Максимум в логических единицах |
| `Physical Minimum` | `0x3` | `0x35` | Минимум в физических единицах |
| `Physical Maximum` | `0x4` | `0x45` | Максимум в физических единицах |
| `Unit Exponent` | `0x5` | `0x55` | Десятичный порядок единиц (доп. код) |
| `Unit` | `0x6` | `0x65` | Идентификатор единиц (HID 1.11, таблица Units) |
| `Report Size` | `0x7` | `0x75` | Размер одного поля в битах |
| `Report ID` | `0x8` | `0x85` | Идентификатор отчёта (1..255) |
| `Report Count` | `0x9` | `0x95` | Число полей данного размера |
| `Push` | `0xA` | `0xA4` | Сохранить глобальные настройки в стеке |
| `Pop` | `0xB` | `0xB4` | Восстановить настройки из стека |

Расчёт размера:

- бит на одну группу = `Report Size × Report Count`;
- байт на группу = `ceil(Report Size × Report Count / 8)`;
- при наличии `Report ID` в начале каждого отчёта добавляется 1 байт;
- кодирование одного `Report Size` действует для всех последующих `Input`/`Output`/`Feature`,
  пока не будет изменено.

Logical vs Physical:

- **Logical** — диапазон значений, которые реально приходят в отчёте.
- **Physical** — диапазон в физических величинах (например, 0–200 °C).
- Пример: датчик 0–200 °C с шагом 2 °C → `Logical Min=0`, `Logical Max=100`
  (101 значение), `Physical Min=0`, `Physical Max=200`, `Unit=Temperature`.

## 5. Local items

Действуют только до следующего Main item; после него очищаются.

| Item | Тег | Префикс (size=1) | Назначение |
|---|---|---|---|
| `Usage` | `0x0` | `0x09` | Usage ID (или 32-битный Usage с Usage Page) |
| `Usage Minimum` | `0x1` | `0x19` | Начало диапазона usage |
| `Usage Maximum` | `0x2` | `0x29` | Конец диапазона usage |
| `Designator Index` | `0x3` | `0x39` | Индекс физического элемента |
| `Designator Minimum` | `0x4` | `0x49` | Начало диапазона designator |
| `Designator Maximum` | `0x5` | `0x59` | Конец диапазона designator |
| `String Index` | `0x7` | `0x79` | Индекс строки |
| `String Minimum` | `0x8` | `0x89` | Начало диапазона строк |
| `String Maximum` | `0x9` | `0x99` | Конец диапазона строк |
| `Delimiter` | `0xA` | `0xA9` | Разделитель альтернативных usage |

## 6. Частые Usage Page и Usage ID

| Usage Page | Код | Типичные Usage ID |
|---|---|---|
| Generic Desktop | `0x01` | `0x01` Pointer, `0x02` Mouse, `0x04` Joystick, `0x05` Game Pad, `0x06` Keyboard, `0x07` Keypad, `0x30` X, `0x31` Y, `0x32` Z, `0x38` Wheel, `0x39` Hat switch |
| Simulation Controls | `0x02` | руль, педали, throttle |
| Keyboard/Keypad | `0x07` | `0x04` A … `0x1D` Z, `0x1E` 1 … `0x27` 0, `0x28` Enter, `0x29` Escape, `0x2A` Backspace, `0x2B` Tab, `0x2C` Space, `0x39` Caps Lock, `0xE0`–`0xE7` модификаторы |
| LED | `0x08` | `0x01` Num Lock, `0x02` Caps Lock, `0x03` Scroll Lock |
| Button | `0x09` | `0x01` Button 1, `0x02` Button 2, … |
| Consumer | `0x0C` | `0x01` Consumer Control, `0x30` Power, `0xB0` Play, `0xB5` Next Track, `0xB6` Previous Track, `0xCD` Play/Pause, `0xE2` Mute, `0xE9` Volume Up, `0xEA` Volume Down |
| Digitizers | `0x0D` | touchscreen, pen, digitizer |
| Vendor-defined | `0xFF00`–`0xFFFF` | собственные отчёты; в примерах ниже используется `0xFF00` |

Примечание: 16-битные Usage Page кодируются 2 байтами (`0x06 0x00 0xFF`), а
Usage с 16-битным ID — тоже 2 байтами (`0x0A 0x01 0x00`).

## 7. Пример: клавиатура (boot-совместимая, Report ID нет)

```text
05 01        Usage Page (Generic Desktop)
09 06        Usage (Keyboard)
A1 01        Collection (Application)
05 07        Usage Page (Keyboard/Keypad)
19 E0        Usage Minimum (Left Control)
29 E7        Usage Maximum (Right GUI)
15 00        Logical Minimum (0)
25 01        Logical Maximum (1)
75 01        Report Size (1)
95 08        Report Count (8)
81 02        Input (Data, Var, Abs)        # 8 бит модификаторов
95 01        Report Count (1)
75 08        Report Size (8)
81 01        Input (Constant, Array, Abs)  # reserved byte
95 05        Report Count (5)
75 01        Report Size (1)
05 08        Usage Page (LED)
19 01        Usage Minimum (Num Lock)
29 05        Usage Maximum (Kana)
91 02        Output (Data, Var, Abs)       # 5 LEDs
95 01        Report Count (1)
75 03        Report Size (3)
91 01        Output (Constant, Array, Abs) # padding до байта
95 06        Report Count (6)
75 08        Report Size (8)
15 00        Logical Minimum (0)
25 65        Logical Maximum (101)
05 07        Usage Page (Keyboard/Keypad)
19 00        Usage Minimum (0)
29 65        Usage Maximum (101)
81 00        Input (Data, Array, Abs)      # 6 keycodes
C0           End Collection
```

Итог: 8 байт input (8 модификаторов + reserved + 6 keycodes) и 1 байт output
(5 LED + 3 padding бита). `Report Size × Report Count` первой группы = 1×8 = 8 бит.

## 8. Пример: мышь (3 кнопки + X/Y)

```text
05 01        Usage Page (Generic Desktop)
09 02        Usage (Mouse)
A1 01        Collection (Application)
09 01        Usage (Pointer)
A1 00        Collection (Physical)
05 09        Usage Page (Button)
19 01        Usage Minimum (Button 1)
29 03        Usage Maximum (Button 3)
15 00        Logical Minimum (0)
25 01        Logical Maximum (1)
95 03        Report Count (3)
75 01        Report Size (1)
81 02        Input (Data, Var, Abs)        # 3 кнопки
95 01        Report Count (1)
75 05        Report Size (5)
81 03        Input (Constant, Var, Abs)    # padding
05 01        Usage Page (Generic Desktop)
09 30        Usage (X)
09 31        Usage (Y)
15 81        Logical Minimum (-127)
25 7F        Logical Maximum (127)
75 08        Report Size (8)
95 02        Report Count (2)
81 06        Input (Data, Var, Rel)        # перемещение X/Y
C0           End Collection
C0           End Collection
```

Итог: 4 байта input (1 байт кнопок + padding + X + Y). Значения `15 81` и
`25 7F` — знаковые `-127` и `+127`; `81 06` — относительные оси.

## 9. Пример: Consumer Control (мультимедиа)

```text
05 0C        Usage Page (Consumer)
09 01        Usage (Consumer Control)
A1 01        Collection (Application)
05 0C        Usage Page (Consumer)
15 00        Logical Minimum (0)
26 FF 03     Logical Maximum (1023)
19 00        Usage Minimum (0)
2A FF 03     Usage Maximum (1023)
75 10        Report Size (16)
95 01        Report Count (1)
81 00        Input (Data, Array, Abs)      # 16-битный usage ID
C0           End Collection
```

Итог: 2 байта input; хост интерпретирует 16-битное значение как Usage ID из
Consumer Page (например, `0x00E9` — Volume Increment). Для двух фиксированных
клавиш можно задать `Report Size=1`, `Report Count=2` и перечислить Usage перед
`Input (Data, Var, Abs)`.

## 10. Пример: vendor-defined (4 байта Input/Output/Feature)

```text
06 00 FF     Usage Page (Vendor-defined 0xFF00)
09 01        Usage (Vendor Usage 1)
A1 01        Collection (Application)
15 00        Logical Minimum (0)
26 FF 00     Logical Maximum (255)
75 08        Report Size (8)
95 04        Report Count (4)
09 01        Usage (Vendor Usage 1)
81 02        Input (Data, Var, Abs)        # 4 байта input
09 01        Usage (Vendor Usage 1)
91 02        Output (Data, Var, Abs)       # 4 байта output
09 02        Usage (Vendor Usage 2)
B1 02        Feature (Data, Var, Abs)      # 4 байта feature
C0           End Collection
```

Итог: 29 байт; каждый отчёт — 4 байта, если Report ID не используется.
При добавлении `85 01` (`Report ID=1`) каждый отчёт на шине становится 5 байт:
1 байт ID + 4 байта данных.

## 11. Report ID, упаковка и padding

- `Report ID` (`0x85`) действует на все последующие Main items до следующего `Report ID`;
- при его использовании **каждый** отчёт (input/output/feature) начинается с байта ID;
- нельзя смешивать отчёты с ID и без ID в одном интерфейсе;
- биты упаковываются от младшего к старшему внутри байта;
- если сумма бит не кратна 8, добавляют `Input (Constant, ...)`/`Output (Constant, ...)`
  с нужным `Report Size`/`Report Count`, чтобы выровнять отчёт по байтам;
- `wMaxPacketSize` endpoint'а должен вмещать `1 + ceil(бит / 8)` при наличии ID.

## 12. Разбор через hidrd и hid-tools

Справочно (только чтение дескриптора; для доступа к hidraw/usbfs могут
потребоваться права root или udev-правило доступа — см.
[`linux-host.md`](linux-host.md) §2.4):

```bash
# Бинарный report descriptor из sysfs → человекочитаемый вид
hid-decode /sys/bus/usb/devices/1-1:1.0/report_descriptor

# hidrd: hex → спецификация и обратно
hidrd-convert -i hex -o spec report.hex
hidrd-convert -i spec -o hex report.spec > report.hex

# Дамп дескриптора и отчётов (справочно, требует прав root/capabilities;
# hid-recorder пишет дамп в файл, hid-replay — воспроизводит, т.е. отправляет отчёты устройству)
sudo usbhid-dump -d 1234:5678 -e descriptor
sudo hid-recorder /dev/hidraw0
sudo hid-replay /dev/hidraw0 recording.txt
```

При разборе проверяйте:

- каждую строку `Usage Page`, `Usage`, `Collection` и парные `End Collection`;
- `Report Size`/`Report Count` перед каждым `Input`/`Output`/`Feature`;
- знаковость `Logical Minimum`/`Maximum` (особенно отрицательные значения);
- итоговый размер отчёта и наличие padding.

## 13. Типовые ошибки

| Ошибка | Симптом | Исправление |
|---|---|---|
| Нет `Collection (Application)` | Хост не принимает дескриптор | Открыть `A1 01` в начале и `C0` в конце |
| Несбалансированные `Collection`/`End Collection` | Ошибка разбора | Посчитать открытия и закрытия |
| `Logical Maximum 255` записан 1 байтом (`25 FF`) | Хост видит `-1` | Использовать 2 байта: `26 FF 00` |
| `Report Size`/`Report Count` не заданы перед Main | Мусорные поля | Явно задавать Global-поля перед каждым `Input`/`Output`/`Feature` |
| Забыт padding | Отчёт «плывёт»/неверная длина | Добавить `Constant`-поля до границы байта |
| Report ID не учтён в `wMaxPacketSize` | Отчёт обрезается | Добавить 1 байт к размеру пакета |
| Usage Page не переключён перед Usage | Неверная семантика | Ставить `Usage Page` перед группой Usage |
| Слишком широкий `Logical Minimum`/`Maximum` | Хост неверно масштабирует | Сузить диапазон до реальных значений |
| Vendor Page задана как `0xFF` (1 байт) | Некорректный Usage Page | Использовать 16-битный `06 00 FF` |
| Нет `Feature`/`Output` в дескрипторе, а прошивка их шлёт | Хост игнорирует/ошибка | Описать все отчёты в дескрипторе |

## 14. Чек-лист

- [ ] Есть `Collection (Application)` и парный `End Collection`.
- [ ] Все `Usage` относятся к актуальной `Usage Page`.
- [ ] `Report Size × Report Count` дают ожидаемый размер каждого отчёта.
- [ ] Padding добавлен до целого байта.
- [ ] `Logical Min/Max` знаковые и корректно закодированы по размеру.
- [ ] `Physical Min/Max` и `Unit` используются только там, где нужны.
- [ ] `Report ID` согласован между дескриптором, прошивкой и хостом.
- [ ] `wDescriptorLength` и `wMaxPacketSize` учитывают все байты (включая ID).
- [ ] Дескриптор разбирается `hid-decode`/`hidrd-convert` без ошибок.
- [ ] Boot-интерфейс (если объявлен) имеет фиксированный формат отчётов.

## 15. Источники

- USB HID 1.11/1.12, §6.2.2 (report descriptor, items, Global/Local/Main); USB HID Usage Tables.
- Спецификации USB 2.0/3.x (дескрипторы, запросы).
- Документация ядра Linux: `Documentation/hid`, `hidraw`, `usbhid`.
- Документация libusb 1.0, hidapi, hid-tools, usbhid-dump.
- Инструменты: HID Descriptor Tool (USB-IF), `hidrd`, `hid-tools`, `usbhid-dump`.
- Смежные файлы: [`hid-descriptors.md`](hid-descriptors.md), [`hid-requests.md`](hid-requests.md),
  [`firmware-mcu.md`](firmware-mcu.md).
