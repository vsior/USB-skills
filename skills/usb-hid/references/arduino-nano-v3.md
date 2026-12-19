# Arduino Nano v3.0 (USB Type-C, ATmega328PB): USB-UART мост и V-USB HID

> Справочник по плате Arduino Nano v3.0 с USB Type-C и ATmega328PB: почему у неё нет
> аппаратного USB и «настоящего» HID, чем отличается USB-UART мост от V-USB, как
> сделать HID low-speed на V-USB, какие нужны доработки, fuse/загрузчик и как
> диагностировать результат на Linux. Конкретная разводка зависит от производителя
> платы и требует проверки по схеме и маркировке.

## 1. Назначение и границы

Что покрывает справочник:

- идентификацию платы и MCU (ATmega328PB и возможные варианты), маркировку USB-UART моста;
- объяснение, почему USB Type-C на такой плате — это **USB-UART мост**, а не HID;
- варианты получения HID: V-USB (программный USB 1.1 low-speed) с аппаратной доработкой
  или переход на плату с аппаратным USB;
- схему подключения V-USB, распиновку ATmega328PB/Arduino Nano, тактирование 16 МГц;
- fuse/lock, загрузчик и ограничения прошивки;
- шаблоны `usbconfig.h` и скелет прошивки V-USB HID;
- дескрипторы, HID-запросы и ограничения low-speed;
- диагностику на Linux и чек-лист.

Что НЕ покрывает:

- полный проект V-USB и сборку библиотеки `usbdrv` (версия и исходники — отдельно);
- гарантированную электрическую схему конкретной платы: производители «Nano v3.0 Type-C»
  различаются мостом, разводкой D+/D−, наличием CC-резисторов, источником 3.3 В;
- работу с аппаратным USB на других MCU (ATmega32U4, RP2040, STM32) — см.
  [`firmware-mcu.md`](firmware-mcu.md) и [`end-to-end.md`](end-to-end.md);
- общий скилл по CDC ACM (будущий `usb-cdc`).

> **Проверять маркировку.** Не все «Nano v3.0 Type-C» несут ATmega328PB — встречаются
> ATmega328P и другие варианты. Корпус ATmega328PB — TQFP-32; дополнительные
> периферийные выводы 328PB могут быть не выведены на колодки Nano. Сверяться с
> datasheet ATmega328PB и схемой конкретной платы.

## 2. Характеристики платы и MCU

ATmega328PB (по datasheet Microchip):

| Параметр | Значение |
|---|---|
| Ядро | AVR, 8-бит (megaAVR, picoPower) |
| Тактовая частота платы | 16 МГц (внешний кварц/резонатор) |
| Питание | 5 В (штатно для Nano); диапазон 1.8–5.5 В по datasheet, но USB-тракт рассчитан на 5 В |
| Flash | 32 КБ (включая секцию загрузчика) |
| SRAM | 2 КБ |
| EEPROM | 1 КБ |
| Аппаратный USB-контроллер | **Нет** |
| Интерфейсы | UART (PD0/PD1), SPI (PB2–PB5), TWI, 2× USART (у 328PB), таймеры, ADC |
| Корпус | TQFP-32 (у части исполнений); дополнительные выводы 328PB не всегда выведены |

Arduino Nano v3.0 (типовая компоновка; уточнять по схеме):

| Узел | Что типично |
|---|---|
| USB-разъём | USB Type-C |
| USB-UART мост | CH340C/CH340G, FT232RL, CP2102/CP2102N, PL2303 и др. — **уточнять по маркировке, схеме и `lsusb -v`** |
| Питание | `5V`, `3V3`, `VIN`, `GND` |
| Цифровые | `D0`–`D13` (D0/D1 — UART RX/TX к мосту) |
| Аналоговые | `A0`–`A7` (A6/A7 — только аналоговые входы) |
| Программирование | ICSP (SPI: PB3–PB5 + RESET), UART-загрузчик через мост |

Что уточнить по схеме и маркировке:

| Вопрос | Почему важно |
|---|---|
| Какой именно USB-UART мост | От моста зависят VID/PID, драйвер (`ch341`/`ftdi_sio`/`cp210x`/`pl2303`) и класс |
| Есть ли CC pull-down 5.1 кОм на линиях CC1/CC2 | Без них USB Type-C хост может не подать VBUS/данные |
| Куда идут D+/D− от Type-C | Только к мосту или есть возможность переключить на MCU |
| Откуда берётся 3.3 В | У части плат `3V3` формирует CH340/регулятор с ограничением по току |
| Как разведены PD2/PD4 | Свободны ли для V-USB (D2/D4 на колодке) |
| Есть ли кварц 16 МГц | Нужен для точного тайминга V-USB |
| Загрузчик и fuse | Зависят от производителя и версии платы |

## 3. USB-тракт и USB-UART мост

Типовая цепочка на платах без аппаратного USB:

```text
USB Type-C (хост)
   │  D+/D− (и CC при корректной разводке)
   ▼
USB-UART мост (CH340/FT232/CP210x/PL2303 ...)
   │  TX → PD0 (RXD MCU), RX ← PD1 (TXD MCU)
   ▼
ATmega328PB
```

- Хост видит **мост**, а не ATmega328PB: VID/PID, класс и строки принадлежат мосту.
- USB-UART мост даёт **виртуальный COM-порт** (в обиходе «CDC ACM»; фактический класс
  зависит от моста), но **не HID**: у CH340/FT232/CP210x обычно vendor-specific класс
  с драйверами `ch341`/`ftdi_sio`/`cp210x` и узлом `/dev/ttyUSB*`; CDC ACM-мосты дают
  `/dev/ttyACM*`.
- Типовые VID/PID мостов (проверять `lsusb -v` — ревизии и клоны бывают разными):

| Мост | Типовой VID:PID | Драйвер Linux | Узел | Класс |
|---|---|---|---|---|
| CH340/CH341 | `1a86:7523` (типовой для CH340; у CH341 PID может отличаться — сверять `lsusb -v`) | `ch341` | `/dev/ttyUSB*` | vendor-specific |
| FT232R | `0403:6001` | `ftdi_sio` | `/dev/ttyUSB*` | vendor-specific |
| CP2102/CP2102N | `10c4:ea60` | `cp210x` | `/dev/ttyUSB*` | vendor-specific |
| PL2303 | `067b:2303` | `pl2303` | `/dev/ttyUSB*` | vendor-specific |
| CDC ACM (другой мост/MCU) | зависит от устройства | `cdc_acm` | `/dev/ttyACM*` | `0x02` (CDC) |

> Формулировка для отчётов и документации: «виртуальный COM-порт (в обиходе CDC ACM;
> фактический класс зависит от моста), но не HID».

## 4. Почему нет native USB HID

У ATmega328PB нет аппаратного USB-контроллера, поэтому «из коробки» на плате:

- нет интерфейса с `bInterfaceClass = 0x03` (HID);
- нет `/dev/hidrawN` и HID-дескриптора `0x21`/report descriptor `0x22`;
- хост не опрашивает HID class requests (`GET_REPORT`, `SET_REPORT`, `GET/SET_IDLE`,
  `GET/SET_PROTOCOL`) у ATmega328PB — их некому обслуживать;
- нет boot protocol (клавиатура/мышь) «из коробки» — BIOS/UEFI не увидит HID-клавиатуру.

Когда USB-UART уместен: обмен данными с ПК, отладочная консоль, загрузка прошивки
через загрузчик, логи, простые команды. Почему не подходит для HID: класс устройства
задаёт мост; прошивка ATmega328PB не управляет USB-транзакциями и дескрипторами,
поэтому HID-интерфейс через мост не получить.

## 5. Варианты решения

| Вариант | Что это | Плюсы | Минусы |
|---|---|---|---|
| **A. USB-UART/CDC ACM без доработки** | Плата как есть: Type-C → мост → UART | Ничего не паять; работает загрузчик | **Не HID**: нет `bInterfaceClass=0x03`, hidraw, boot protocol; свой протокол/драйвер |
| **B. V-USB (программный USB)** | D+ на PD2/INT0, D− на PD4, внешний кварц 16 МГц, pull-up на D−/стабилитроны, доработка Type-C | Настоящий HID (boot-клавиатура/мышь, vendor-defined), недорого | Только low-speed 1.5 Мбит/с, только control+interrupt; тайминги критичны; пайка/резка дорожек; ограничение отчёта ≤ 8 байт |
| **C. Плата с аппаратным USB** | ATmega32U4 (Pro Micro/Leonardo), RP2040, STM32 и т.п. | Аппаратный USB FS, штатные HID-стеки (LUFA/TinyUSB/HAL), полноценный HID | Другая плата; перенос кода/схемы |

Практический вывод: если нужен именно HID и нет требований к минимуму деталей —
вариант C обычно проще и надёжнее. V-USB оправдан, когда плата уже есть и важна
стоимость/малый корпус, а скорости low-speed достаточно (клавиатура, мышь, простые
отчёты).

## 6. Схема подключения V-USB

V-USB реализует USB 1.1 low-speed (1.5 Мбит/с) программно, бит-бенгом на GPIO.
Для ATmega328PB (16 МГц, 5 В) типовое подключение:

| Сигнал | Вывод MCU | Arduino Nano | Примечание |
|---|---|---|---|
| D+ | PD2 / INT0 | D2 | Вход прерывания для детекта шины (на Nano — PD2/INT0) |
| D− | PD4 | D4 | Обычный GPIO (по `usbconfig.h`) |
| GND | GND | GND | Общий с хостом |
| VBUS/питание | 5V (USB) | 5V/VIN | Питание платы 5 В |
| Pull-up на D− | через 1.5 кОм к 3.3 В | — | Сигнализирует low-speed устройство (для low-speed подтягивается D−) |
| Стабилитроны | 3.6 В на D+ и D− на GND | — | Ограничивают 5 В уровни до ~3.6 В |
| Последовательные резисторы | по документации V-USB | — | Согласование/защита линий |
| 3.3 В для pull-up | отдельный LDO/источник | — | `3V3` платы может зависеть от моста и иметь малый ток |
| Управляемый pull-up (опц.) | свободный GPIO + транзистор | — | Для `usbDeviceConnect()`/`usbDeviceDisconnect()`; **не PD2/PD4** |

```text
        ┌───────────────┐
        │  USB Type-C   │  (D+/D− от моста ОТКЛЮЧИТЬ или отдельный разъём)
        │  (только V-USB│
        │   линии)      │
        └───┬───────┬───┘
            │D+     │D−
            │       │
         ┌──┴──┐  ┌─┴──┐
         │3.6В │  │3.6В│   стабилитроны на GND
         │zener│  │zener
         └──┬──┘  └─┬──┘
            │       │
           [R]     [R]    последовательные резисторы (по V-USB docs)
            │       │
     D+ ────┤       ├──── D− (PD4, Arduino D4)
     PD2/INT0 (Arduino D2)   │
                         [1.5k]
                            │
                          3.3V  (отдельный источник/LDO, проверить ток)
```

Предупреждения:

- **Пайка и резка дорожек** — только с явным подтверждением пользователя. Сначала
  проверить схему платы и найти, где D+/D− идут к мосту.
- **Нельзя одновременно** держать USB-UART мост и V-USB на одних D+/D− — конфликт шины.
  Нужно разорвать линии моста (или использовать отдельный USB-разъём для V-USB).
- **Type-C**: проверить наличие CC pull-down 5.1 кОм на CC1/CC2 и корректную разводку
  D+/D−. Не рассчитывать, что переделка заработает без CC-резисторов.
- **Источник 3.3 В**: у части плат `3V3` формируется CH340/регулятором и имеет
  ограничение по току; при отключении моста он может пропасть. Проверить схему; при
  необходимости — отдельный LDO.
- **Управляемый pull-up** (1.5 кОм на D−) требует свободного GPIO и транзистора;
  PD2/PD4 заняты D+/D−. V-USB не управляет pull-up «на PD2» — это отдельная схема.
- Питание при 3.3 В: V-USB на 16 МГц при 3.3 В выходит за штатный диапазон частот
  ATmega328PB — поэтому обычно 5 В + стабилитроны.

## 7. Распиновка ATmega328PB / Arduino Nano

| Arduino Nano | Порт MCU | Альтернативная функция | Примечание |
|---|---|---|---|
| D0 | PD0 | RXD | UART к USB-UART мосту (TX моста) |
| D1 | PD1 | TXD | UART к USB-UART мосту (RX моста) |
| D2 | PD2 | INT0 | **V-USB D+** (вход прерывания) |
| D3 | PD3 | INT1 / PWM | |
| D4 | PD4 | — | **V-USB D−** |
| D5 | PD5 | PWM | |
| D6 | PD6 | PWM | |
| D7 | PD7 | — | |
| D8 | PB0 | — | |
| D9 | PB1 | PWM | |
| D10 | PB2 | SS | |
| D11 | PB3 | MOSI | ICSP (ISP) |
| D12 | PB4 | MISO | ICSP (ISP) |
| D13 | PB5 | SCK | ICSP (ISP); встроенный LED |
| A0 | PC0 | ADC0 | |
| A1 | PC1 | ADC1 | |
| A2 | PC2 | ADC2 | |
| A3 | PC3 | ADC3 | |
| A4 | PC4 | ADC4 / SDA | |
| A5 | PC5 | ADC5 / SCL | |
| A6 | — | ADC6 (только аналог) | У ATmega328PB — аналоговый вход; наличие на колодке уточнять |
| A7 | — | ADC7 (только аналог) | У ATmega328PB — аналоговый вход; наличие на колодке уточнять |
| 5V | — | Питание 5 В | |
| 3V3 | — | 3.3 В | Уточнить источник и ток |
| GND | — | Земля | |
| VIN | — | Вход внешнего питания | |
| RESET | PC6/RESET | Сброс | |

Примечания:

- PD2/PD4 (V-USB) **не конфликтуют** с UART PD0/PD1 (USB-UART мост).
- ISP/ICSP занимает PB3–PB5 (MOSI/MISO/SCK) + RESET; при использовании этих выводов
  для другой периферии ISP может быть недоступен.
- ATmega328PB в TQFP-32 имеет дополнительные периферийные выводы (второй USART,
  TWI, таймеры), которые могут быть не разведены на колодки Nano — сверяться с
  datasheet и схемой.

## 8. Тактирование 16 МГц

| Параметр | Требование |
|---|---|
| `F_CPU` | `16000000UL` |
| `USB_CFG_CLOCK_KHZ` | `16000` |
| Источник | Внешний **кварц** 16 МГц (предпочтительно) |
| Резонатор | Керамический — риск по допуску/стабильности для USB-таймингов |
| Внутренний RC 8 МГц | **Не использовать** для V-USB |
| Питание | 5 В + стабилитроны (при 3.3 В 16 МГц вне штатного диапазона) |

V-USB чувствителен к точности тактирования: частота должна соответствовать
`USB_CFG_CLOCK_KHZ`, иначе хосты будут видеть ошибки CRC/таймауты. Кварц 16 МГц —
наиболее предсказуемый вариант; при отклонении частоты или использовании резонатора
перепроверять `usbconfig.h` и документацию V-USB.

## 9. Fuse, lock, загрузчик

| Параметр | Что делать |
|---|---|
| Компилятор | `avr-gcc -mmcu=atmega328pb` (Clang/LLVM или avr-gcc) |
| Прошиватель | `avrdude -p m328pb` (сигнатура 328PB отличается от 328P) |
| Fuse/lock | **Только по datasheet ATmega328PB и выбранному загрузчику**; конкретные байты здесь не приводятся |
| Сначала сохранить | Прочитать и сохранить текущие fuse/lock перед любыми изменениями |
| Запись fuse | Только с явным подтверждением пользователя; ошибка fuse может заблокировать чип |
| Загрузчик | Optiboot/штатный загрузчик через UART PD0/PD1 и USB-UART мост; **проверить совместимость с 328PB** (штатный Optiboot 328P не гарантирован) |
| После переделки Type-C под V-USB | Загрузка через мост может стать недоступной → нужен внешний USB-UART или ISP/ICSP |
| При прошивке | Отключить V-USB/pull-up, чтобы не мешать ISP/линиям |

Правила безопасности:

- не выполнять `avrdude` с erase/записью fuse/записью flash без подтверждения;
- перед изменением fuse — сохранить вывод `avrdude -p m328pb -U lfuse:r:-:h -U hfuse:r:-:h -U efuse:r:-:h`;
- не утверждать, что штатный загрузчик 328P заработает на 328PB без проверки.

## 10. Пример `usbconfig.h`

Готовый пример с комментариями: [`../assets/v-usb-usbconfig-nano.h`](../assets/v-usb-usbconfig-nano.h).
Ключевые макросы (имена и значения зависят от версии V-USB — сверять с `usbconfig.h`
/ `usbdrv.h` выбранной версии):

| Макрос | Значение для Nano v3.0 | Комментарий |
|---|---|---|
| `USB_CFG_IOPORTNAME` | `D` | Порт D (PD2/PD4) |
| `USB_CFG_DMINUS_BIT` | `4` | D− на PD4 (Arduino D4) |
| `USB_CFG_DPLUS_BIT` | `2` | D+ на PD2/INT0 (Arduino D2) |
| `USB_CFG_CLOCK_KHZ` | `16000` | Внешний кварц 16 МГц, `F_CPU=16000000UL` |
| `USB_CFG_HAVE_INTRIN_ENDPOINT` | `1` | interrupt IN endpoint для HID |
| `USB_CFG_INTR_POLL_INTERVAL` | `10` | `bInterval` interrupt IN (мс); low-speed допускает 10–255 |
| `USB_CFG_IMPLEMENT_FN_WRITE` | `1` | `usbFunctionWrite` для SET_REPORT/LED |
| `USB_CFG_INTERFACE_CLASS` | `3` | HID |
| `USB_CFG_INTERFACE_SUBCLASS` | `1` (boot) или `0` (non-boot) | Согласовать с протоколом |
| `USB_CFG_INTERFACE_PROTOCOL` | `1` (клавиатура), `2` (мышь), `0` (non-boot) | |
| `USB_CFG_HID_REPORT_DESCRIPTOR_LENGTH` | например `63` для boot-клавиатуры | Точная длина report descriptor |
| `USB_CFG_VENDOR_ID` / `USB_CFG_DEVICE_ID` | собственный/разрешённый VID/PID | TODO: заменить тестовые значения |
| `USB_CFG_VENDOR_NAME` / `USB_CFG_DEVICE_NAME` | строки + длины | ASCII-байты + длины; строковые дескрипторы формирует V-USB (сверить с документацией) |

> **Версия V-USB.** Имена макросов, callback'ов (`usbFunctionSetup`, `usbFunctionWrite`,
> `usbFunctionDescriptor`), `USB_CFG_DESCR_PROPS_*`, `USB_NO_MSG` и регистры INT0
> (`USB_INTR_*`) зависят от версии библиотеки. Сверять с `usbdrv.h`/`usbconfig.h`
> выбранной версии и `<avr/io.h>` для ATmega328PB.

## 11. Обработка HID-запросов в V-USB

Точка входа классовых запросов — `usbFunctionSetup(usbRequest_t *rq)`:

| Запрос | `bRequest` | Что делать |
|---|---|---|
| `GET_REPORT` | `0x01` | Вернуть текущий input/feature-отчёт через `usbMsgPtr`/длину или `usbFunctionRead` |
| `GET_IDLE` | `0x02` | Вернуть 1 байт duration |
| `GET_PROTOCOL` | `0x03` | Вернуть `0`/`1` (только boot) |
| `SET_REPORT` | `0x09` | Для output (LED): вернуть `USB_NO_MSG` и принять данные в `usbFunctionWrite` |
| `SET_IDLE` | `0x0A` | Сохранить duration (0 — все отчёты), вернуть 0 |
| `SET_PROTOCOL` | `0x0B` | Сохранить протокол (boot/report), вернуть 0 |

Правила и особенности:

- Неизвестные запросы **не должны вешать устройство**; поведение STALL — по правилам
  библиотеки (проверить `usbdrv.c` / обработку `usbFunctionSetup` в выбранной версии).
- `SET_REPORT` → вернуть `USB_NO_MSG`, данные придут в `usbFunctionWrite()`; возврат `1`
  означает завершение приёма отчёта.
- `usbFunctionDescriptor(req)` — отдача HID descriptor `0x21` и report descriptor `0x22`;
  в части версий используются `USB_CFG_DESCR_PROPS_HID` / `USB_CFG_DESCR_PROPS_HID_REPORT`.
- Отправка interrupt IN: `if (usbInterruptIsReady()) usbSetInterrupt(report, len);`
  с `len ≤ 8` байт (ограничение low-speed).
- `usbPoll()` вызывать **часто** в главном цикле; избегать длинных ISR и `delay()`.
- Boot-клавиатура — 8 байт, мышь — 3/4 байта, vendor-defined с Report ID — ≤ 8 байт.
- LED-отчёт клавиатуры обычно идёт через control `SET_REPORT` + `usbFunctionWrite`;
  не рассчитывать на interrupt OUT и большие отчёты на low-speed.

## 12. Report descriptor и дескрипторы

Опорные параметры для V-USB HID (low-speed):

| Дескриптор | Поле | Значение |
|---|---|---|
| Device | `bcdUSB` | `0x0110` (USB 1.1, low-speed) |
| Device | `bMaxPacketSize0` | `8` |
| Device | `bDeviceClass` | `0` (класс на интерфейсе) |
| Device | VID/PID | собственный/разрешённый; тестовые `0x16C0:0x05DC` — не для продукта |
| Config | `wTotalLength` | `9 + 9 + 9 + 7 = 34` (один interrupt IN) |
| Config | `bmAttributes` | `0x80` (bus-powered) |
| Config | `bMaxPower` | `0x32` (100 мА) |
| Interface | `bInterfaceClass` | `0x03` (HID) |
| Interface | `bInterfaceSubClass` | `1` (boot) или `0` |
| Interface | `bInterfaceProtocol` | `1` (клавиатура), `2` (мышь), `0` |
| HID `0x21` | `bcdHID` | `0x0111` |
| HID `0x21` | `bNumDescriptors` | `1` |
| HID `0x21` | тип | `0x22` (report) |
| HID `0x21` | `wDescriptorLength` | фактическая длина report descriptor |
| Endpoint | `bEndpointAddress` | `0x81` (IN) |
| Endpoint | `bmAttributes` | `0x03` (interrupt) |
| Endpoint | `wMaxPacketSize` | `8` (≤ 8 для low-speed) |
| Endpoint | `bInterval` | `10` (`0x0A`) — для low-speed обычно 10–255 мс (сверять USB 2.0) |

Полезные файлы скилла:

- [`../assets/descriptors-keyboard.c`](../assets/descriptors-keyboard.c) — полный набор
  дескрипторов boot-клавиатуры (device/config/HID/endpoint/strings/report);
- [`../assets/report-descriptor-keyboard.hex`](../assets/report-descriptor-keyboard.hex) —
  hex-байты report descriptor (63 байта);
- [`../scripts/decode-report-descriptor.sh`](../scripts/decode-report-descriptor.sh) —
  разбор report descriptor;
- [`../scripts/check-hid-descriptor.sh`](../scripts/check-hid-descriptor.sh) — проверка
  configuration descriptor (interface 0x03, HID 0x21, report 0x22, interrupt IN).

## 13. Ограничения low-speed

| Ограничение | Следствие |
|---|---|
| Скорость | Только low-speed 1.5 Мбит/с (V-USB не является аппаратным USB) |
| Типы передач | Только control и interrupt; нет bulk, isochronous, high/full-speed |
| Размер пакета interrupt | `wMaxPacketSize` ≤ 8 байт |
| Интервал | `bInterval` для low-speed обычно 10–255 мс (сверять USB 2.0) |
| Отчёты | Boot-клавиатура 8 байт — впритык; мышь 3/4 байта; vendor-defined с Report ID ≤ 8 |
| Тайминги | Критичны; `usbPoll()` часто; без длинных ISR и `delay()` |
| Применимость | Не заменяет сертифицированный USB-контроллер; не для mass storage/audio/video |
| Питание | Bus-powered, `bMaxPower` по реальному току; следить за обратным питанием |

## 14. Отладка на Linux

Базовые команды:

```bash
lsusb                                  # общий список
lsusb -t                               # дерево шины и драйверы (формат зависит от версии usbutils)
lsusb -v -d VID:PID                    # дескрипторы устройства
cat /sys/bus/usb/devices/*/speed       # 1.5 для low-speed, 12 для full-speed
dmesg -w | grep -iE 'usb|hid|ch341|ftdi_sio|cp210x|pl2303|ttyUSB|ttyACM|low-speed'
```

Ожидаемые признаки V-USB HID:

- `lsusb -v`: `bcdUSB 1.10`, `bMaxPacketSize0 8`, HID descriptor `0x21`,
  `wMaxPacketSize 8`, `bInterval 10`;
- `/sys/bus/usb/devices/.../speed` = `1.5`;
- `dmesg`: `new low-speed USB device`, `hid-generic`, `input`, `hidraw`.

Инструменты: `usbhid-dump`, `hid-recorder`, `hid-decode`, `usbmon`. Скрипты скилла:
[`../scripts/hid-device-info.sh`](../scripts/hid-device-info.sh),
[`../scripts/parse-usbmon-hid.sh`](../scripts/parse-usbmon-hid.sh),
[`../scripts/check-arduino-nano-hid.sh`](../scripts/check-arduino-nano-hid.sh).

Если видно `1a86:7523` / `0403:6001` / `10c4:ea60` / `067b:2303` и драйверы
`ch341` / `ftdi_sio` / `cp210x` / `pl2303` — это **USB-UART мост**, а не HID.

Типовые проблемы:

| Симптом | Вероятная причина | Что проверить |
|---|---|---|
| Устройство не появляется | Нет pull-up/стабилитронов/кварца/фьюзов | Схема, питание, fuse, `USB_CFG_CLOCK_KHZ` |
| `dmesg` ошибки enumeration | D+/D− перепутаны, частоты не совпадают | Полярность, кварц, `usbconfig.h` |
| Нет HID | Конфликт с USB-UART мостом на D+/D− | Разорвать линии моста / отдельный разъём |
| Ошибка дескриптора | `wMaxPacketSize` > 8 или `bInterval` 1 мс | Дескрипторы, USB 2.0 low-speed |
| Нет `/dev/hidrawN` | `bInterfaceClass ≠ 0x03`, `usbhid` не привязан | `lsusb -v`, `dmesg` |
| `Permission denied` | Права на hidraw/usbfs | udev-правила / root |
| NAK на interrupt IN | Норма: данных нет | Не считать ошибкой |

Подробнее — [`debugging.md`](debugging.md) и [`linux-host.md`](linux-host.md).

## 15. Чек-лист

- [ ] Идентифицированы плата, MCU (ATmega328PB?) и USB-UART мост (маркировка, схема, VID/PID).
- [ ] Выбран вариант: USB-UART/CDC (не HID), V-USB HID или плата с native USB.
- [ ] Для V-USB: D+ на PD2/INT0 (D2), D− на PD4 (D4).
- [ ] Pull-up 1.5 кОм с D− на 3.3 В; стабилитроны 3.6 В на D+/D−; последовательные резисторы.
- [ ] Внешний кварц 16 МГц, `F_CPU=16000000UL`, `USB_CFG_CLOCK_KHZ 16000`.
- [ ] USB-UART мост отключён от D+/D− или используется отдельный USB-разъём.
- [ ] Проверен источник 3.3 В (ток, зависимость от моста); при необходимости — LDO.
- [ ] Проверены CC pull-down 5.1 кОм и разводка D+/D− для Type-C.
- [ ] Fuse/lock прочитаны и сохранены; запись — только с подтверждением; загрузчик совместим с 328PB.
- [ ] Дескрипторы: `bcdUSB 0x0110`, `bMaxPacketSize0 8`, interface `0x03`, HID `0x21`, report `0x22`, `wMaxPacketSize ≤ 8`, `bInterval` low-speed.
- [ ] Прошивка: `usbFunctionSetup`, `usbFunctionWrite`, `usbFunctionDescriptor`, `usbSetInterrupt`/`usbInterruptIsReady`, `usbPoll` в цикле.
- [ ] Проверены `lsusb -v`, `dmesg`, `/dev/hidrawN`, `usbmon`, запущен `check-arduino-nano-hid.sh`.
- [ ] Безопасность: не выполнялись erase/запись fuse/flash без подтверждения; предупреждение о пайке/резке дорожек выдано.

## 16. Источники

- Datasheet ATmega328PB (Microchip) и официальные app notes; при расхождении приоритет у datasheet.
- Документация V-USB (Objective Development), `usbdrv`/`usbconfig.h` выбранной версии; лицензия V-USB (GPLv2/коммерческая) — проверить перед использованием.
- Схема Arduino Nano v3.0 конкретного производителя (USB-UART мост, CC-резисторы, питание 3.3 В).
- Datasheet CH340/CH341, FT232R, CP2102/CP2102N, PL2303.
- Спецификации USB 2.0/3.x, USB HID 1.11/1.12, USB HID Usage Tables.
- Документация ядра Linux: `Documentation/usb`, `Documentation/hid`, `hidraw`, `usbmon`, `usbhid`, `ch341`, `ftdi_sio`, `cp210x`.
- Смежные файлы: [`end-to-end.md`](end-to-end.md), [`firmware-mcu.md`](firmware-mcu.md),
  [`debugging.md`](debugging.md), [`linux-host.md`](linux-host.md),
  [`hid-requests.md`](hid-requests.md), [`hid-descriptors.md`](hid-descriptors.md),
  [`report-descriptor.md`](report-descriptor.md), [`../SKILL.md`](../SKILL.md).
