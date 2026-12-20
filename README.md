<div align="center">

# DISTILLER PRO · CYD5

**Мониторинг температуры на ESP32-2432S028R с двумя USB**

ST7789 320×240 · XPT2046 · Wi-Fi · до трёх DS18B20 · RGB · звук

[![Установить](https://img.shields.io/badge/USB-УСТАНОВИТЬ_CYD5-137C67?style=for-the-badge)](https://kevinglasser911-tech.github.io/DISTILLER-PRO-CYD/)
[![Демо](https://img.shields.io/badge/WEB-ДЕМО_ПАНЕЛИ-008F79?style=for-the-badge)](https://kevinglasser911-tech.github.io/DISTILLER-PRO/demo/)

[Руководство](START_RU.txt) · [Прошивки](docs/install/) · [Контрольные суммы](docs/install/SHA256SUMS.txt) · [Исходный проект ESP32-C3](https://github.com/kevinglasser911-tech/DISTILLER-PRO)

</div>

![Пример веб-панели на демонстрационных данных](docs/dashboard.png)

## Какая прошивка нужна

Сборка V1.1.36-CYD5 для классического ESP32 с 4 МБ памяти, дисплеем ST7789 и резистивным сенсором XPT2046. Проверьте контроллер своей ревизии. Для ILI9341 и ESP32-C3 нужен другой профиль.

| Сценарий | Файл | Адрес |
| --- | --- | --- |
| Первая установка или восстановление со стиранием всех данных | [factory.bin](https://raw.githubusercontent.com/kevinglasser911-tech/DISTILLER-PRO-CYD/main/docs/install/DISTILLER-CYD5.factory.bin) | 0x0 |
| Обновление CYD1–4 с min_spiffs и активным app0 без Erase all | [app.bin](https://raw.githubusercontent.com/kevinglasser911-tech/DISTILLER-PRO-CYD/main/docs/install/DISTILLER-CYD5.app.bin) | 0x10000 |

**Полный образ перезаписывает настройки, историю и калибровку.** Перед установкой сохраните данные. Для ручной записи откройте [ESP Tool](https://espressif.github.io/esptool-js/) в Chrome или Edge, выберите порт и один файл со своим адресом. Если не подключается, удерживайте BOOT, нажмите и отпустите RST, затем отпустите BOOT. После записи нажмите RST.

## Первый запуск

1. Коснитесь центра каждой из пяти мишеней и отпускайте экран между точками. Для повторной калибровки удерживайте главный экран 2,5 секунды.
2. Подключитесь к сети THERMO-CONTROL и откройте [192.168.4.1](http://192.168.4.1). Задайте пароль точки доступа. Веб-панель унаследована от основной версии. Старые пункты выбора TFT и OTA не используйте. Обновляйте CYD5 через USB.
3. Откройте «Датчики» и запустите поиск. DATA датчиков подключите к GPIO27 с подтяжкой 4,7 кОм к 3,3 В. GPIO35 предназначен для измерения напряжения через согласованный делитель.
4. В меню «Сигналы» проверьте вкладки «Свет» и «Звук». Внешний динамик подключайте при отключённом питании к разъёму усилителя P4. Оповещения о пороге и аварии включаются отдельно.

## Сборка и проверка

Arduino-ESP32 4.0.0, ESP32 Dev Module, 4 MB, Minimal SPIFFS. Установите Adafruit GFX, Adafruit BusIO, Adafruit ST7735 and ST7789, U8g2_for_Adafruit_GFX, DallasTemperature, OneWire, PubSubClient и XPT2046_Touchscreen.

~~~sh
arduino-cli compile --fqbn esp32:esp32:esp32:PartitionScheme=min_spiffs DISTILLER_Pro
node tests/menu.cjs
~~~

Проверены сборка, запись приложения и контрольная сумма на ESP32-D0WD-V3. Программный тест проверяет зоны касания и приоритет сигналов. Проверьте фактический отклик, показания и сигнализацию на своей плате. Это вспомогательная индикация.

