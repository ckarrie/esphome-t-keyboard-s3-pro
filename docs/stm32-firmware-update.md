# STM32-Firmware auf V2 aktualisieren

Auf jeder Tastenplatine sitzt ein STM32G030F6P6. Er liest die Tasten, wählt die Displays aus und steuert die LEDs. Geräte mit der LilyGO-Firmware **V1** können die LED-Farbe nicht richtig setzen: Die Firmware fügt beim Farbton nur Bits hinzu, statt den Wert zu ersetzen, und verwirft Werte über 104. Die LEDs bleiben dann zwischen Rot und Orange, nur Helligkeit und Sättigung wirken. Bis zum Update zeigt die Komponente warme Farbtöne orange und kalte weiß. LilyGO hat das im Januar 2025 mit **V2** behoben ([Commit c32783d](https://github.com/Xinyuan-LilyGO/T-Keyboard-S3-Pro/commit/c32783d2e251e27f8d5bc0a4b5913fc0ce961b2b), Issue [Xinyuan-LilyGO/T-Keyboard-S3-Pro#7](https://github.com/Xinyuan-LilyGO/T-Keyboard-S3-Pro/issues/7)).

**Welche Version läuft?** Die Komponente schreibt bei V1 eine Warnung ins Log („runs firmware V1“). Im Beispiel [`media-menu`](../examples/media-menu/) zeigt *Optionen → Geräteinfo* die Version unten auf H4 an.

**Warum nicht über den ESP32?** Der ROM-Bootloader des STM32 erwartet I²C an PB6/PB7. Auf der Platine liegt der I²C-Bus aber an PB8/PB9, und PB6 ist die Taste H4. Das Update geht deshalb nur über einen der beiden Debug-Stecker auf der Rückseite der Tastenplatine. Der USB-C-Anschluss führt nur zum ESP32.

## Materialliste

| Teil | Wofür | Hinweis |
|---|---|---|
| **ST-Link V2** (Original oder Klon, ca. 3–5 €) | Weg A (SWD), empfohlen | Am einfachsten: kein Boot-Modus, keine Brücke nötig |
| *oder* **USB-UART-Adapter mit 3,3-V-Pegel** (CP2102, CH340, FT232 …) | Weg B (UART) | Pegel auf **3,3 V** stellen, 5 V schaden dem STM32. Ersatzweise geht jedes 3,3-V-Board als USB-Seriell-Brücke, z. B. ESP32, RP2040 oder Raspberry Pi. |
| **Kabel mit 4-poligem JST-SH-Stecker, 1,0 mm Raster** | Anschluss an die Buchse | Auf der Platine sitzt JUSHUO AFC10-S04PCA-00, kompatibel zu JST SH. Gut geeignet: einseitig vercrimpte Kabel mit offenen Enden oder Qwiic/STEMMA-QT-Kabel. Nach **Pinnummer** verdrahten, nicht nach Kabelfarbe. JST GH (1,25 mm) und ZH (1,5 mm) passen nicht. |
| Dupont-Jumperkabel (Buchse/Stecker) | Verbindung zum Adapter | |
| Nur Weg B: ein kurzes Drahtstück oder Jumperkabel | Brücke für den Boot-Modus | |
| USB-C-Kabel | Stromversorgung des Keyboards | |
| PC mit [STM32CubeProgrammer](https://www.st.com/en/development-tools/stm32cubeprog.html) | Flashen | Alternativ auf der Kommandozeile mit [`stm32flash`](https://sourceforge.net/projects/stm32flash/) (UART) oder `STM32_Programmer_CLI` (Teil von STM32CubeProgrammer) |
| Firmware-Datei V2 | | siehe unten |

## Firmware-Datei

Die Dateien liegen im Repository [Xinyuan-LilyGO/T-Keyboard-S3-Pro](https://github.com/Xinyuan-LilyGO/T-Keyboard-S3-Pro), Branch [`stm32cubeg0-firmware-package_V1.6.2`](https://github.com/Xinyuan-LilyGO/T-Keyboard-S3-Pro/tree/stm32cubeg0-firmware-package_V1.6.2), Ordner [`firmware/`](https://github.com/Xinyuan-LilyGO/T-Keyboard-S3-Pro/tree/stm32cubeg0-firmware-package_V1.6.2/firmware). Der Quellcode dazu ist [`examples/Original_Test`](https://github.com/Xinyuan-LilyGO/T-Keyboard-S3-Pro/tree/stm32cubeg0-firmware-package_V1.6.2/examples/Original_Test). Die Zahl hinter `Drive_` ist die I²C-Adresse:

| Modul | Datei | Download |
|---|---|---|
| Host (Tastenplatine am ESP32) | [`…[STM32G030F6P6_Drive_0x01]…_firmware_V2_202501231722.hex`](https://github.com/Xinyuan-LilyGO/T-Keyboard-S3-Pro/blob/stm32cubeg0-firmware-package_V1.6.2/firmware/%EF%BC%88%E4%BF%AE%E5%A4%8DLED%E7%9A%84HUE%E5%80%BC%E8%AE%BE%E7%BD%AE%E5%A4%B1%E8%B4%A5%E9%97%AE%E9%A2%98%EF%BC%89%5BSTM32G030F6P6_Drive_0x01%5D%5BT-Keyboard-S3-Pro_V1.0%5D%5BOriginal_Test%5D_firmware_V2_202501231722.hex) | [direkt herunterladen](https://github.com/Xinyuan-LilyGO/T-Keyboard-S3-Pro/raw/stm32cubeg0-firmware-package_V1.6.2/firmware/%EF%BC%88%E4%BF%AE%E5%A4%8DLED%E7%9A%84HUE%E5%80%BC%E8%AE%BE%E7%BD%AE%E5%A4%B1%E8%B4%A5%E9%97%AE%E9%A2%98%EF%BC%89%5BSTM32G030F6P6_Drive_0x01%5D%5BT-Keyboard-S3-Pro_V1.0%5D%5BOriginal_Test%5D_firmware_V2_202501231722.hex) |
| Erweiterungsmodul (Standard `ext_address: 0x02`) | [`…[STM32G030F6P6_Drive_0x02]…_firmware_V2_202501231722.hex`](https://github.com/Xinyuan-LilyGO/T-Keyboard-S3-Pro/blob/stm32cubeg0-firmware-package_V1.6.2/firmware/%EF%BC%88%E4%BF%AE%E5%A4%8DLED%E7%9A%84HUE%E5%80%BC%E8%AE%BE%E7%BD%AE%E5%A4%B1%E8%B4%A5%E9%97%AE%E9%A2%98%EF%BC%89%5BSTM32G030F6P6_Drive_0x02%5D%5BT-Keyboard-S3-Pro_V1.0%5D%5BOriginal_Test%5D_firmware_V2_202501231722.hex) | [direkt herunterladen](https://github.com/Xinyuan-LilyGO/T-Keyboard-S3-Pro/raw/stm32cubeg0-firmware-package_V1.6.2/firmware/%EF%BC%88%E4%BF%AE%E5%A4%8DLED%E7%9A%84HUE%E5%80%BC%E8%AE%BE%E7%BD%AE%E5%A4%B1%E8%B4%A5%E9%97%AE%E9%A2%98%EF%BC%89%5BSTM32G030F6P6_Drive_0x02%5D%5BT-Keyboard-S3-Pro_V1.0%5D%5BOriginal_Test%5D_firmware_V2_202501231722.hex) |

Auf der Kommandozeile lädst du die Host-Datei gleich unter einfachem Namen herunter:

```bash
curl -L -o tkeyboard_host_v2.hex "https://github.com/Xinyuan-LilyGO/T-Keyboard-S3-Pro/raw/stm32cubeg0-firmware-package_V1.6.2/firmware/%EF%BC%88%E4%BF%AE%E5%A4%8DLED%E7%9A%84HUE%E5%80%BC%E8%AE%BE%E7%BD%AE%E5%A4%B1%E8%B4%A5%E9%97%AE%E9%A2%98%EF%BC%89%5BSTM32G030F6P6_Drive_0x01%5D%5BT-Keyboard-S3-Pro_V1.0%5D%5BOriginal_Test%5D_firmware_V2_202501231722.hex"
```

Die Dateinamen enthalten chinesische Zeichen und Klammern. Benenne die Datei nach dem Download am besten um, z. B. in `tkeyboard_host_v2.hex`. **Achte auf die richtige Adresse:** Eine Host-Platine mit `Drive_0x02` würde der ESP32 nicht mehr als Host finden.

## Die Stecker

Beide Buchsen sitzen auf der **Rückseite der Tastenplatine** („T-Keyboard-S3-Pro_Keyboard“), siehe Fotos bei LilyGO: [UART-Stecker](https://github.com/Xinyuan-LilyGO/T-Keyboard-S3-Pro/blob/stm32cubeg0-firmware-package_V1.6.2/image/9.jpg), [SWD-Stecker](https://github.com/Xinyuan-LilyGO/T-Keyboard-S3-Pro/blob/stm32cubeg0-firmware-package_V1.6.2/image/7.jpg). Gegebenenfalls musst du dafür das Gehäuse öffnen. Pin 1 ist jeweils der Pin, dessen Name im Aufdruck links steht.

| Pin | X1 „GND +3.3V SWCLK SWDIO“ (SWD) | X2 „RX TX +3.3V GND“ (UART) |
|---|---|---|
| 1 | GND | RX des STM32 (PA3, USART2) |
| 2 | +3,3 V | TX des STM32 (PA2, USART2) |
| 3 | SWCLK = PA14 = **BOOT0** | +3,3 V |
| 4 | SWDIO = PA13 | GND |

Die Belegung stammt aus dem LilyGO-Schaltplan [`SCH_T-Keyboard-S3-Pro_Keyboard_V1.1.pdf`](https://github.com/Xinyuan-LilyGO/T-Keyboard-S3-Pro/blob/main/project/SCH_T-Keyboard-S3-Pro_Keyboard_V1.1.pdf).

> **Strom:** Versorge das Keyboard wie gewohnt über USB-C und lass +3,3 V des Adapters **unverbunden**. Zwei Spannungsquellen gegeneinander können Adapter oder Board beschädigen. Verbinde nur GND und die Signalleitungen.

## Weg A: ST-Link über SWD (empfohlen)

### Verkabelung

| ST-Link | X1 Pin |
|---|---|
| GND | 1 (GND) |
| *(3,3 V nicht anschließen)* | 2 |
| SWCLK | 3 (SWCLK) |
| SWDIO | 4 (SWDIO) |

Manche ST-Link-Originale brauchen die Zielspannung als Referenz. Bei ihnen verbindest du den Pin „VAPP“ bzw. „T_VCC“ mit X1 Pin 2: Das ist ein Messeingang, keine Versorgung. Die üblichen USB-Stick-Klone haben diesen Eingang nicht. Dort bleibt 3,3 V frei.

### Flashen mit STM32CubeProgrammer

1. Keyboard per USB-C mit Strom versorgen, ST-Link an X1 anschließen und am PC einstecken.
2. STM32CubeProgrammer starten und rechts **ST-LINK** wählen.
3. Einstellungen: *Port* `SWD`, *Frequency* z. B. 4000 kHz, *Mode* `Normal`, *Access port* 0, *Reset mode* `Software reset`. „Under reset“ geht nicht, weil NRST nicht am Stecker liegt. Klappt die Verbindung nicht, versuche *Mode* `Hot plug` oder eine niedrigere Frequenz.
4. **Connect** klicken. Im Log sollte „Device name: STM32G03x/STM32G04x“ erscheinen.
5. Optional sichern: Unter **Memory & File editing** Adresse `0x08000000`, Größe `0x8000` lesen und über *Read → Save As* speichern. Ist der Ausleseschutz aktiv, schlägt das fehl, das ist dann eben so.
6. Links **Erasing & Programming** öffnen. Unter *File path* die `.hex`-Datei wählen und *Verify programming* sowie *Run after programming* anhaken. Die Startadresse kommt aus der Hex-Datei.
7. **Start Programming** klicken. Nach „File download complete“ und erfolgreicher Prüfung auf **Disconnect** klicken.
8. ST-Link abziehen und das Keyboard einmal stromlos machen.

Auf der Kommandozeile:

```bash
STM32_Programmer_CLI -c port=SWD mode=Normal -w tkeyboard_host_v2.hex -v -rst
```

## Weg B: USB-UART-Adapter

Hier startet der STM32 seinen eingebauten Bootloader. Dazu muss **BOOT0 (X1 Pin 3, SWCLK) beim Einschalten auf 3,3 V liegen**. Die LilyGO-Firmware stellt den STM32 dafür passend ein (Option-Byte „BOOT0 vom Pin“).

> Der Drucktaster des Drehreglers ist *nicht* BOOT0, er liegt an PA12. Halten des Knopfs startet also keinen Bootloader.

### Verkabelung

| USB-UART-Adapter | Keyboard |
|---|---|
| GND | X2 Pin 4 (GND) |
| TX | X2 Pin 1 (RX des STM32) |
| RX | X2 Pin 2 (TX des STM32) |
| *(3,3 V / VCC nicht anschließen)* | |
| | **Brücke:** X1 Pin 3 (SWCLK/BOOT0) mit X1 Pin 2 (+3,3 V) |

TX und RX werden über Kreuz verbunden.

### In den Bootloader starten

1. Keyboard vom USB-C-Kabel trennen.
2. Adapter wie oben anschließen und die Brücke an X1 Pin 2 ↔ Pin 3 stecken.
3. Keyboard per USB-C einschalten. Jetzt läuft der Bootloader des STM32: Tasten, LEDs und die Auswahl der Displays reagieren nicht, und der ESP32 meldet im Log, dass der Host nicht antwortet. Das ist richtig so.
4. **Keine Tasten drücken**, solange der Bootloader läuft, vor allem nicht H4: PB6 ist dessen I²C-Takt.

Tipp: Erkennt der PC den Bootloader nicht, startest du zusätzlich den ESP32 im Download-Modus (BOOT-Taste beim Einstecken halten). Dann ist der I²C-Bus ruhig.

### Flashen mit STM32CubeProgrammer

1. Rechts **UART** wählen. *Port* ist der Adapter, z. B. `/dev/ttyUSB0` oder `COM5`.
2. Einstellungen: *Baudrate* `115200`, *Parity* `Even`, *Data bits* 8, *Stop bits* 1, *Flow control* `Off`, *RTS*/*DTR* ohne Funktion.
3. **Connect** klicken. Antwortet der Bootloader nicht, Keyboard noch einmal mit gesteckter Brücke stromlos machen und neu einschalten, dann erneut verbinden. Prüfe auch TX/RX.
4. **Erasing & Programming** öffnen, `.hex`-Datei wählen, *Verify programming* anhaken und **Start Programming** klicken.
5. **Disconnect** klicken, Keyboard vom Strom trennen, **die Brücke entfernen** und den Adapter abziehen.

Unter Linux geht es ohne STM32CubeProgrammer mit [`stm32flash`](https://sourceforge.net/projects/stm32flash/) (Paket `stm32flash`). Parität „even“ ist dort voreingestellt:

```bash
stm32flash -b 115200 -w tkeyboard_host_v2.hex -v /dev/ttyUSB0
```

Falls `/dev/ttyUSB0` keine Rechte hat: Benutzer in die Gruppe `dialout` aufnehmen (`sudo usermod -aG dialout $USER`, dann neu anmelden).

## Prüfen

1. Keyboard normal einschalten, ohne Brücke und ohne Adapter.
2. Im ESPHome-Log darf die Warnung „runs firmware V1“ nicht mehr erscheinen.
3. Im Beispiel [`media-menu`](../examples/media-menu/): *Optionen → Geräteinfo* zeigt „STM32-Firmware V2“. *Optionen → LED-Test → Farbton* wechselt jetzt sichtbar die Farbe.

## Wenn etwas schiefgeht

- **Der ESP32 findet den Host nicht mehr:** Prüfe die Adresse in der Hex-Datei (`Drive_0x01` für den Host). Flashe sonst die richtige Datei nach.
- **Bei Weg B startet der Bootloader nicht:** Die Brücke muss *beim Einschalten* stecken. Prüfe GND und die Kreuzung von TX/RX, und auch die Baudrate. Notfalls nimmst du Weg A.
- **Der Flash-Vorgang bricht ab:** Kein Problem, der Bootloader im ROM lässt sich nicht überschreiben. Starte den Vorgang einfach neu.

## Links

- LilyGO-Repository: [Xinyuan-LilyGO/T-Keyboard-S3-Pro](https://github.com/Xinyuan-LilyGO/T-Keyboard-S3-Pro)
- Branch mit der STM32-Firmware: [`stm32cubeg0-firmware-package_V1.6.2`](https://github.com/Xinyuan-LilyGO/T-Keyboard-S3-Pro/tree/stm32cubeg0-firmware-package_V1.6.2), dort [`firmware/`](https://github.com/Xinyuan-LilyGO/T-Keyboard-S3-Pro/tree/stm32cubeg0-firmware-package_V1.6.2/firmware) und der Quellcode [`examples/Original_Test`](https://github.com/Xinyuan-LilyGO/T-Keyboard-S3-Pro/tree/stm32cubeg0-firmware-package_V1.6.2/examples/Original_Test)
- LilyGO-Anleitung zum Flashen: [README, Abschnitt STM32CubeProgrammer](https://github.com/Xinyuan-LilyGO/T-Keyboard-S3-Pro/blob/stm32cubeg0-firmware-package_V1.6.2/README.md#stm32cubeprogrammer)
- Fix für den Farbton: [Commit c32783d](https://github.com/Xinyuan-LilyGO/T-Keyboard-S3-Pro/commit/c32783d2e251e27f8d5bc0a4b5913fc0ce961b2b), [Issue #7](https://github.com/Xinyuan-LilyGO/T-Keyboard-S3-Pro/issues/7)
- Schaltplan der Tastenplatine: [`SCH_T-Keyboard-S3-Pro_Keyboard_V1.1.pdf`](https://github.com/Xinyuan-LilyGO/T-Keyboard-S3-Pro/blob/main/project/SCH_T-Keyboard-S3-Pro_Keyboard_V1.1.pdf), alle Schaltpläne im Ordner [`project/`](https://github.com/Xinyuan-LilyGO/T-Keyboard-S3-Pro/tree/main/project)
- [STM32CubeProgrammer](https://www.st.com/en/development-tools/stm32cubeprog.html) (ST, kostenlose Registrierung nötig)
- [stm32flash](https://sourceforge.net/projects/stm32flash/)
- [Datenblatt STM32G030](https://www.st.com/resource/en/datasheet/stm32g030f6.pdf)
- [ST AN2606](https://www.st.com/resource/en/application_note/an2606-introduction-to-system-memory-boot-mode-on-stm32-mcus-stmicroelectronics.pdf): Bootloader-Pins und Boot-Modus der STM32
