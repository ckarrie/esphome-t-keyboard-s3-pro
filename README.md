# ESPHome für LilyGO T-Keyboard-S3-Pro

[ESPHome](https://esphome.io)-External-Component für das [LilyGO T-Keyboard-S3-Pro](https://github.com/Xinyuan-LilyGO/T-Keyboard-S3-Pro). Unterstützt das Host-Modul (ESP32-S3, 4 Tasten mit Display, Drehgeber mit Drucktaster) und das optionale Erweiterungsmodul (in der Konfiguration `ext`; STM32G030, 5 Tasten E1–E5 mit Display). Die Komponente stellt bereit:

- **Display für [LVGL](https://esphome.io/components/lvgl/)**: alle 128×128-Displays von Host und Erweiterungsmodul als *eine* virtuelle Fläche. Die Anordnung ist frei wählbar, z. B. eine Reihe oder zwei Reihen übereinander.
- **Hot-Plug des Erweiterungsmoduls**: An- und Abstecken wird erkannt. Die Displays werden neu initialisiert, und ein Trigger erlaubt ein LVGL-Neuzeichnen.
- **Tasten** als `binary_sensor`, dazu ein `connected`-Sensor für das Erweiterungsmodul.
- **Tasten-LEDs**: pro Taste Farbe mit Effekt (an, blinken, pulsieren) als Rückmeldung, z. B. bei Home-Assistant-Ereignissen.
- **USB-HID (Makro-Tastatur)**: zusammen mit ESPHomes `tinyusb_keyboard` Shortcuts, Medientasten und mit `type_text` ganze Texte senden, inklusive deutschem Layout mit Umlauten.

> ⚠️ **Status: experimentell.**
>
> - Auf echter Hardware getestet: Host- und Erweiterungsmodul mit ST7735-Displays, Tasten, LEDs und Hot-Plug.
> - Noch ungetestet: USB-HID, siehe [Grenzen und offene Punkte](#grenzen-und-offene-punkte).
> - Das I²C-Protokoll der STM32-Firmware wurde aus den [LilyGO-Beispielen](https://github.com/Xinyuan-LilyGO/T-Keyboard-S3-Pro/tree/arduino-esp32-libs_V2.0.14/examples) nachgebaut.
> - Rückmeldungen und PRs sind willkommen.

## Inhalt

- [Bezeichnungen](#bezeichnungen)
- [Wie die Hardware funktioniert](#wie-die-hardware-funktioniert)
- [Installation](#installation)
- [Erster Hardware-Test](#erster-hardware-test)
- [Konfiguration](#konfiguration)
- [Hot-Plug: An- und Abstecken des Erweiterungsmoduls](#hot-plug-an--und-abstecken-des-erweiterungsmoduls)
- [Ausrichtung / Layout zur Laufzeit wechseln](#ausrichtung--layout-zur-laufzeit-wechseln)
- [USB-HID (Makro-Tastatur)](#usb-hid-makro-tastatur)
- Beispiele:
  - [VLC per HTTP steuern](#beispiel-vlc-per-http-steuern)
  - [Bedienpanel mit Medien, Zuhause, Spielen und Arbeit](#beispiel-bedienpanel-mit-medien-zuhause-spielen-und-arbeit)
  - [Arbeitsalltag (Menü mit Kategorien)](#beispiel-arbeitsalltag-menü-mit-kategorien)
- [Ideen und Anwendungsfälle](#ideen-und-anwendungsfälle)
- [Grenzen und offene Punkte](#grenzen-und-offene-punkte)
- [Credits und Lizenz](#credits-und-lizenz)

## Bezeichnungen

| Modul | Konfiguration | Tasten | Hinweis |
|---|---|---|---|
| Host-Modul (ESP32-S3 + STM32) | `device: host` | H1–H4, Knopf (`key: knob`) | läuft auch allein |
| Erweiterungsmodul (STM32G030) | `device: ext` | E1–E5 | per Hot-Plug an- und absteckbar |

## Wie die Hardware funktioniert

```
                 SPI (MOSI 40, SCLK 41, DC 39, RST 38) – gemeinsam für alle 9 Displays
ESP32-S3 ───────────────┬──────────────────────────────┐
   │                    │                              │
   │ I²C (SDA 42,       ▼                              ▼
   │      SCL 2)   Host-Displays 1–4             Ext-Displays 1–5
   ├──► STM32 Host  (0x01): CS der Host-Displays, Tasten, LEDs
   └──► STM32 Ext   (0x02): CS der Ext-Displays, Tasten, LEDs
```

**Drehgeber und Knopf**

- Drehen läuft direkt an den ESP32 (GPIO4/GPIO5, `rotary_encoder`).
- Der **Drucktaster des Knopfs** hängt dagegen am Host-STM32 als `KEY5`. Du liest ihn wie eine Taste: `key: knob` (= Host-Taste 5).
- **BOOT0 des STM32** ist PA14 = SWCLK am SWD-Stecker auf der Rückseite der Tastenplatine, nicht KEY5. Der Knopf liegt an PA12.
- Tasten lösen also keinen Bootloader aus. Den Bootloader brauchst du nur fürs Firmware-Update.

**LEDs**

- 14 WS2812C pro Modul, 2 je Taste (laut STM32-Firmware):
  - Taste 1 = LED 0+1
  - Taste 2 = 3+4
  - Taste 3 = 6+7
  - Taste 4 = 9+10
  - Taste 5 = 12+13
- Die LEDs 2, 5, 8 und 11 liegen zwischen den Tasten.
- ⚠️ **LED-Farben brauchen STM32-Firmware V2.**
  - Die ältere LilyGO-Firmware V1 (Version `0x01`) setzt beim Farbton nur zusätzliche Bits und verwirft Werte über 104.
  - Die Komponente erkennt V1 und warnt im Log.
  - Mit V1 zeigt sie warme Farbtöne (Rot, Orange, Gelb, Magenta) orange und kalte (Grün, Cyan, Blau, Violett) weiß. So bleiben z. B. „spielt“ (grün → weiß) und „pausiert“ (gelb → orange) unterscheidbar.
  - Mit V2 erscheinen automatisch die echten Farben.
  - Über den ESP32 lässt sich die Firmware nicht aktualisieren. Nötig ist ein ST-Link oder ein 3,3-V-USB-UART-Adapter.
  - Anleitung, Verkabelung und Materialliste: [STM32-Firmware auf V2 aktualisieren](docs/stm32-firmware-update.md).

**Displays und SPI**

- Alle Displays hängen am **selben SPI-Bus**.
- Welches Display Daten annimmt, legt der zuständige STM32 über seine Chip-Select-Leitungen fest (I²C-Register `0x01`).
- Die Komponente leitet jeden LVGL-Flush an die überlappenden Displays weiter.
- Bei einem CS-Wechsel schreibt sie die Auswahl zweimal und wartet jeweils `cs_delay` (Standard 10 ms). Ein einzelner quittierter Schreibzugriff ließ im Hardware-Test das falsche Display ausgewählt.
- Am besten eignen sich daher ruhige UIs ohne Daueranimation über viele Displays.
- Jeder Redraw blockiert die Hauptschleife.
- LVGL zeichnet ein Objekt auch dann neu, wenn ein Style auf den gleichen Wert gesetzt wird.
  - Periodische Render-Lambdas sollten Farben daher nur bei Änderung setzen (siehe `examples/media-menu/style.h`).
  - Sonst erzeugt jede Sekunde ein Display-Wechsel, und Laufschriften stocken.
- Ändern sich in einem Frame mehr als 32 Bereiche, zeichnet LVGL die ganze Fläche neu. Das Bedienpanel erhöht das Limit deshalb mit `build_flags: [-DLV_INV_BUF_SIZE=256]`.
- HTTPS-Abrufe (TLS-Handshake: mehrere Sekunden CPU) gehören in einen eigenen Task auf Core 0 mit niedriger Priorität. Auf Core 1 mit höherer Priorität als die Hauptschleife halten sie den Display-Flush an.
- LilyGO empfiehlt bei mehreren Modulen höchstens **10 MHz SPI** (Standard hier).

## Installation

```yaml
external_components:
  - source: github://ckarrie/esphome-t-keyboard-s3-pro
    components: [tkeyboard_s3_pro]
```

Vollständige, in CI kompilierte Konfigurationen:

- [`example.yaml`](example.yaml): LVGL-Kacheln, Drehgeber, LEDs, Hot-Plug
- [`example-hid.yaml`](example-hid.yaml): USB-Makro-Tastatur mit Medientasten, Shortcuts, F13/F14, Textbaustein und Lautstärke per Drehgeber
- [`examples/hardware-test/`](examples/hardware-test/): **Erster Test auf echter Hardware**, ohne USB-HID (USB bleibt frei für Flashen und Logs), siehe [unten](#erster-hardware-test)
- [`examples/vlc-http/vlc-http.yaml`](examples/vlc-http/vlc-http.yaml): VLC-Lautstärke und Playlist per HTTP, ohne USB-HID (siehe [Einrichtung](#beispiel-vlc-per-http-steuern))
- [`examples/media-menu/media-menu.yaml`](examples/media-menu/media-menu.yaml): Bedienpanel für das Host-Modul, optional mit Erweiterungsmodul: Medien → VLC (per HTTP), BT-Control (Medientasten als Bluetooth-Tastatur), Sonos (per UPnP im LAN), IPTV (IPTVnator-Fernbedienung) oder WSB (Mapscore auf wannspieltbig.de), Zuhause (Home Assistant), Spiele → ABC, Zahlen und Farben, Arbeit (Timer, Termine, Teams) sowie Optionen, siehe [unten](#beispiel-bedienpanel-mit-medien-zuhause-spielen-und-arbeit)
- [`examples/daily-work/`](examples/daily-work/): Bedienpult für den Arbeitsalltag mit Kategorien (Home Assistant, Tools, Work), Unteransichten (E-Auto, Timer, Rechner), Werte per Drehgeber und Benachrichtigungen per LED, siehe [unten](#beispiel-arbeitsalltag-menü-mit-kategorien)

Das Minimum:

```yaml
esp32:
  variant: esp32s3
  flash_size: 8MB
  framework:
    type: esp-idf

psram:
  mode: octal
  speed: 80MHz

i2c:
  sda: GPIO42
  scl: GPIO2
  frequency: 400kHz
  scan: false          # 0x01/0x02 liegen außerhalb des Scan-Bereichs

spi:
  clk_pin: GPIO41
  mosi_pin: GPIO40

tkeyboard_s3_pro:
  id: keyboard
  on_ext_connected:
    - lvgl.widget.redraw:

display:
  - platform: tkeyboard_s3_pro
    id: keys_display
    model: ST7735      # oder GC9107 (ältere Geräte)
    dc_pin: GPIO39
    reset_pin: GPIO38
    layout: row

lvgl:
  displays: [keys_display]
  buffer_size: 25%
  byte_order: big_endian
```

Für die Hintergrundbeleuchtung (GPIO1) und den Drehgeber (GPIO4/GPIO5) nimmst du die Standard-Komponenten `ledc` + `light` bzw. `rotary_encoder` (siehe [`example.yaml`](example.yaml)).

## Erster Hardware-Test

[`examples/hardware-test/hardware-test.yaml`](examples/hardware-test/hardware-test.yaml) prüft alle Funktionen ohne USB-HID. Der USB-C-Port bleibt dadurch frei für Flashen und Logs (`logger.hardware_uart: USB_SERIAL_JTAG`).

1. `secrets.yaml` mit `wifi_ssid` und `wifi_password` neben die YAML legen. WLAN ist optional, ohne erreichbares WLAN öffnet das Gerät einen Hotspot.
2. Host und Erweiterungsmodul zusammenstecken.
3. Per USB flashen und Logs ansehen:

   ```bash
   esphome run examples/hardware-test/hardware-test.yaml   # flashen + Logs
   esphome logs examples/hardware-test/hardware-test.yaml  # nur Logs
   ```

   Startet das Flashen nicht, weil z. B. die Werks-Firmware den USB-Port als HID-Tastatur belegt, bringst du den ESP32 einmalig von Hand in den Download-Modus. Laut LilyGO hältst du dazu die „BOOT-0“-Taste beim Anstecken gedrückt. Danach klappt das Flashen automatisch.

**Was du prüfst:**

| Test | Erwartet | Wenn nicht |
|---|---|---|
| Log nach dem Start (`dump_config`) | Host `0x01` und Ext `0x02` „connected“, Firmware-Versionen | Host fehlt: Strom trennen, Knopf beim Einschalten nicht drücken. Ext fehlt: neu anstecken, E5 nicht drücken |
| Seite „keys“: jedes Display zeigt H1–H4 bzw. E1–E5 mit weißem 2-px-Rahmen | Reihenfolge passt, Rahmen auf allen vier Seiten sichtbar | Reihenfolge falsch: `panels:` anpassen. Rahmen fehlt an einer Seite: Offsets bzw. `model` prüfen |
| Taste drücken | Kachel wird blau, Zähler steigt, die LEDs der Taste leuchten, Log `E3 pressed (1 x)` | Keine Reaktion: `Read delay` erhöhen (siehe unten) |
| Knopf drehen | Wert auf H1 und im Log | Richtung falsch: `pin_a`/`pin_b` tauschen |
| Knopf drücken | Wechsel auf Seite „colors“ | – |
| Seite „colors“: Streifen R, G, B, W | Rot oben, dann Grün, Blau, Weiß | Rot und Blau vertauscht: `color_order: RGB`. Farben invertiert: `invert_colors: false`. Alles schwarz/weiß/Rauschen: `model: GC9107` |
| Erweiterungsmodul abziehen und wieder anstecken | Log „disconnected“/„connected“, die Displays zeigen wieder ihren Inhalt | Log und `Extension connected`-Sensor prüfen |
| Buttons „LED test 1/2“ | LED-Testmuster der STM32-Firmware | – |

**Live-Tuning** (Home Assistant oder Webserver auf Port 80)

Mit `CS delay` (Standard 10 ms) und `Read delay` (Standard 0 µs) stellst du das I²C-Timing ein, ohne neu zu flashen:

1. Bei Bildfehlern oder Inhalten auf dem falschen Display `CS delay` erhöhen.
2. Bleibt das Bild sauber, `CS delay` senken. Das macht das Neuzeichnen schneller.
3. Reagieren Tasten nicht, `Read delay` erhöhen.
4. Die funktionierenden Werte in deine Konfiguration eintragen (`cs_delay`, `read_delay`).

Über Rückmeldungen dazu freue ich mich (Issue).

## Konfiguration

### Hub `tkeyboard_s3_pro`

| Option | Standard | Beschreibung |
|---|---|---|
| `address` | `0x01` | I²C-Adresse des Host-STM32 |
| `ext_address` | `0x02` | I²C-Adresse des STM32 im Erweiterungsmodul |
| `key_poll_interval` | `20ms` | Abfrageintervall der Tasten |
| `presence_interval` | `500ms` | Intervall der Präsenzprüfung (Hot-Plug) |
| `connect_delay` | `300ms` | So lange muss ein angestecktes Erweiterungsmodul stabil antworten, bevor er verwendet wird (Entprellen des Steckers) |
| `cs_delay` | `10ms` | Wartezeit nach jedem der beiden CS-Schreibzugriffe. Der Hardware-Test nutzt `20ms` |
| `read_delay` | `0us` | Wartezeit zwischen Register-Schreiben und -Lesen (manche LilyGO-Beispiele nutzen 20 ms) |
| `led_mode` | – | Beim Verbinden setzen: `normal`, `free`, `test_1`, `test_2` |
| `led_brightness` | – | LED-Helligkeit (0–100), die beim Verbinden gesetzt wird |
| `led_update_interval` | `50ms` | Takt der Tasten-LED-Effekte (`set_key_led`) |
| `on_ext_connected` | – | Automation, wenn das Erweiterungsmodul angesteckt wurde. Seine Displays sind dann bereits initialisiert (schwarz) |
| `on_ext_disconnected` | – | Automation, wenn das Erweiterungsmodul abgezogen wurde |
| `hid` | – | USB-HID-Textausgabe: `keyboard_id`, `keyboard_layout` (`us`/`de`), `key_delay` (Standard `20ms`). Siehe [USB-HID](#usb-hid-makro-tastatur) |

### Display `platform: tkeyboard_s3_pro`

| Option | Standard | Beschreibung |
|---|---|---|
| `model` | `ST7735` | Display-Controller: `ST7735` oder `GC9107` (steht in LilyGOs `pin_config.h`) |
| `dc_pin` | **erforderlich** | `GPIO39` |
| `reset_pin` | – | `GPIO38`, gemeinsamer Hardware-Reset. Jedes Modul erhält bei der Initialisierung zusätzlich einen Software-Reset |
| `data_rate` | `10MHz` | SPI-Takt |
| `invert_colors` | `true` | IPS-Displays brauchen Invertierung |
| `color_order` | `BGR` | Auf `RGB` stellen, falls Rot und Blau vertauscht sind |
| `panel_rotation` | `0` | Dreht das Bild *jedes* Displays (0/90/180/270), z. B. wenn das Gerät hochkant steht |
| `layout` | `row` | Vordefinierte Anordnung, siehe unten |
| `panels` | – | Eigene Anordnung, ersetzt `layout` |
| `width`/`height` | automatisch | Größe der virtuellen Fläche. Standard: umschließt alle Displays |

#### Layouts

| `layout` | Anordnung | Fläche |
|---|---|---|
| `row` | `[H1 H2 H3 H4][E1 E2 E3 E4 E5]` | 1152×128 |
| `stacked` | `[H1 H2 H3 H4]` über `[E1 E2 E3 E4 E5]` | 640×256 |
| `host` | `[H1 H2 H3 H4]` (ohne Erweiterungsmodul) | 512×128 |

Eigene Anordnung, z. B. Erweiterungsmodul links vom Host:

```yaml
    panels:
      - {device: ext, index: 1, x: 0,    y: 0}
      - {device: ext, index: 2, x: 128,  y: 0}
      - {device: ext, index: 3, x: 256,  y: 0}
      - {device: ext, index: 4, x: 384,  y: 0}
      - {device: ext, index: 5, x: 512,  y: 0}
      - {device: host,  index: 1, x: 640,  y: 0}
      - {device: host,  index: 2, x: 768,  y: 0}
      - {device: host,  index: 3, x: 896,  y: 0}
      - {device: host,  index: 4, x: 1024, y: 0}
```

Index 1 ist das Display, dessen CS/Taste auf Bit 4 liegt (bei LilyGO „Screen 1“). Stimmt die Reihenfolge nicht mit deinem Gerät überein, passt du `x`/`y` an.

### Tasten und Verbindungsstatus `binary_sensor`

```yaml
binary_sensor:
  - platform: tkeyboard_s3_pro
    name: Host key 1
    device: host     # host (Tasten 1–4, 5 = Knopf) | ext (Tasten 1–5)
    key: 1
  - platform: tkeyboard_s3_pro
    name: Knob button
    key: knob        # Drucktaster des Drehgebers = Host-Taste 5 (KEY5)
  - platform: tkeyboard_s3_pro
    name: Extension connected
    type: connected
    device: ext
```

Beim Abziehen des Erweiterungsmoduls gehen seine Tasten auf `OFF`.

### LED-Aktionen

```yaml
- tkeyboard_s3_pro.set_led_mode:
    device: host      # host | ext
    mode: normal      # normal | free | test_1 | test_2

# Pro Taste mit Effekt (schaltet das Modul automatisch in den Free Mode)
- tkeyboard_s3_pro.set_key_led:
    device: ext
    key: 3            # 1–5 (Host-Taste 5 = LEDs am Knopf)
    effect: blink     # off | solid | blink | fade | alternate (die zwei LEDs der Taste im Wechsel), templatable
    hue: 0            # 0–360: 0 rot, 30 orange, 120 grün, 210 blau
    saturation: 100   # 0–100
    brightness: 60    # 0–100
    period: 800ms     # Dauer eines Blink-/Puls-/Wechselzyklus

# Roh: beliebige LEDs gleichzeitig in einer Farbe (Free Mode)
- tkeyboard_s3_pro.set_leds:
    device: ext
    hue: 200
    saturation: 100
    brightness: 50
    leds: 0x3FFF      # Bit i = LED i (0–13), siehe Zuordnung oben
    clear: true       # übrige LEDs ausschalten
```

- **Aus Lambdas:** `id(keyboard).set_key_led(DEVICE_EXT, 3, LED_EFFECT_FADE, 120, 100, 40, 3000);` (Namespace `esphome::tkeyboard_s3_pro`).
- **Effekte:** Der Hub berechnet sie alle `led_update_interval` und schickt nur Änderungen.
  - Das ist wichtig: Der STM32 arbeitet I²C-Befehle aus einer Warteschlange mit max. 100 Einträgen ab.
  - Zu viele LED-Befehle würden die Display-Umschaltung verzögern.
- **Zurück zum STM32:** Bei `normal`/`test_*` per `set_led_mode` übernimmt wieder der STM32 die LEDs. In `normal` leuchtet die gedrückte Taste kurz.

## Hot-Plug: An- und Abstecken des Erweiterungsmoduls

1. Der Hub prüft alle `presence_interval`, ob das Erweiterungsmodul per I²C antwortet. Schlägt das Lesen der Tasten mehrfach fehl, gilt es sofort als getrennt.
2. **Abstecken:** Seine Displays werden beim Zeichnen übersprungen, seine Tasten gehen auf `OFF`, und `on_ext_disconnected` wird ausgelöst.
3. **Anstecken:** Nach `connect_delay` werden alle Displays des Erweiterungsmoduls per Software-Reset neu initialisiert und schwarz gefüllt. Danach wird `on_ext_connected` ausgelöst. LVGL weiß nichts vom neuen Display, deshalb sorgt `lvgl.widget.redraw:` dafür, dass alles neu gezeichnet wird.
4. **Phantom-Tastendrücke:** Ein frisch angestecktes Modul meldet beim Einrasten mitunter Tasten als gedrückt. Tasten, die nach dem Verbinden gedrückt gemeldet werden, ignoriert der Hub deshalb, bis sie losgelassen werden. Das gilt für 500 ms und mindestens drei Tastenabfragen. Die Frist beginnt erst, nachdem `on_ext_connected` gelaufen ist und die Displays initialisiert sind.

Je nach Zustand kannst du auch andere LVGL-Seiten zeigen:

```yaml
tkeyboard_s3_pro:
  on_ext_connected:
    - lvgl.page.show: page_9_keys
    - lvgl.widget.redraw:
  on_ext_disconnected:
    - lvgl.page.show: page_4_keys
```

## Ausrichtung / Layout zur Laufzeit wechseln

- Ein Register, das die Lage des Erweiterungsmoduls (horizontal/vertikal) meldet, gibt es in LilyGOs öffentlichem Code nicht.
- Zur Laufzeit lassen sich aber Anordnung und Drehung ändern, z. B. über einen Schalter in Home Assistant:

```yaml
select:
  - platform: template
    name: Layout
    options: [row, stacked]
    optimistic: true
    set_action:
      - lambda: |-
          using namespace esphome::tkeyboard_s3_pro;
          bool stacked = x == "stacked";
          for (uint8_t i = 1; i <= 5; i++)
            id(keys_display).set_panel_position(DEVICE_EXT, i,
                stacked ? (i - 1) * 128 : 512 + (i - 1) * 128, stacked ? 128 : 0);
      - lvgl.widget.redraw:
```

- Passend dazu kannst du per `lvgl.page.show` eine LVGL-Seite für die jeweilige Anordnung zeigen.
- Die Fläche (`width`/`height`) ist fest. Sie muss alle Anordnungen umfassen, die du nutzen willst. Setze sie dafür explizit, z. B. `width: 1152`, `height: 256`.
- Weitere Methoden: `set_panel_visible(device, index, bool)` und `set_panel_rotation(degrees)`.

## USB-HID (Makro-Tastatur)

Seit ESPHome 2026.x kann der ESP32-S3 sich über [`tinyusb`](https://esphome.io/components/tinyusb/) und `tinyusb_keyboard` als USB-Tastatur ausgeben. Diese Komponente ergänzt das Tippen von Text.

```yaml
logger:
  hardware_uart: USB_SERIAL_JTAG   # USB_CDC ist mit tinyusb nicht erlaubt

tinyusb:
  on_mount:
    - logger.log: "PC verbunden"

tinyusb_keyboard:
  id: usb_keyboard

tkeyboard_s3_pro:
  id: keyboard
  hid:
    keyboard_id: usb_keyboard
    keyboard_layout: de   # Tastaturlayout, das am PC eingestellt ist: us | de
    key_delay: 20ms       # Abstand zwischen Drücken und Loslassen

binary_sensor:
  - platform: tkeyboard_s3_pro
    device: host
    key: 2
    on_press:
      # Shortcut: Strg+Umschalt+M (Teams stummschalten)
      - tinyusb_keyboard.press: {key: m, modifiers: 0x03}
      - delay: 20ms
      - tinyusb_keyboard.release:
  - platform: tkeyboard_s3_pro
    device: ext
    key: 5
    on_press:
      - tkeyboard_s3_pro.type_text: "Viele Grüße\n"
```

| Aktion / Bedingung | Beschreibung |
|---|---|
| `tinyusb_keyboard.press` / `.release` | Eine Taste (HID-Usage-ID oder `a`–`z`, `0`–`9`) plus `modifiers`: 0x01 Strg, 0x02 Umschalt, 0x04 Alt, 0x08 Win, 0x40 AltGr |
| `tinyusb_keyboard.media_press` / `.media_release` | Medientaste, z. B. `0xE9` lauter, `0xEA` leiser, `0xE2` stumm, `0xCD` Play/Pause, `0xB5`/`0xB6` nächster/vorheriger Titel |
| `tkeyboard_s3_pro.type_text` | Tippt UTF-8-Text (templatable), optional mit `keyboard_layout`. `\n` = Enter, `\t` = Tab |
| `tkeyboard_s3_pro.type_text_cancel` | Bricht das Tippen ab |
| `tkeyboard_s3_pro.is_typing` | Bedingung: tippt gerade |

Nützliche HID-Usage-IDs: F13–F24 = `0x68`–`0x73`, F1–F12 = `0x3A`–`0x45`, Pfeiltasten rechts/links/runter/hoch = `0x4F`/`0x50`/`0x51`/`0x52`, Enter `0x28`, Esc `0x29`, Entf `0x4C`. Vollständige Liste: [USB HID Usage Tables](https://usb.org/document-library/hid-usage-tables-15), Kapitel „Keyboard/Keypad Page“.

**Hinweise:**

- **Tastaturlayout:**
  - HID überträgt Tastenpositionen, keine Zeichen. Der PC übersetzt sie mit seinem eingestellten Layout.
  - `type_text` rechnet deshalb für `us` oder `de` um.
  - Beim deutschen Layout sind Y und Z vertauscht. Umlaute, ß, §, ° und € werden unterstützt, `^` und `` ` `` über Tottaste + Leertaste.
  - Zeichen, die das Layout nicht kennt, werden übersprungen und geloggt.
  - `tinyusb_keyboard.press` mit `key: z` sendet dagegen immer die physische US-Taste Z, auf einem deutschen PC also „y“.
- **Timing:**
  - Drücken und Loslassen in derselben Aktionsliste brauchen ein `delay: 20ms` dazwischen, sonst kann der Tastendruck verloren gehen.
  - `type_text` reiht die Tasten in eine Warteschlange ein und arbeitet sie im Abstand von `key_delay` ab.
  - Die Aktion kehrt sofort zurück. Nachfolgende Aktionen warten also nicht, bis alles getippt ist.
- **USB-Port:**
  - TinyUSB belegt den USB-OTG-Port. Logs gehen dann über `USB_SERIAL_JTAG` oder WLAN.
  - Beide teilen sich beim S3 aber den USB-PHY und die einzige Buchse.
  - Ob serielle Logs neben HID ankommen, ist noch nicht auf Hardware geprüft. Im Zweifel die Logs per WLAN/API lesen.
  - Zum Flashen per Kabel das Gerät mit gedrückter BOOT-Taste anstecken. Danach geht es per OTA.
- `tinyusb_keyboard` und `usb_cdc_acm` schließen sich gegenseitig aus. Eine Maus wird nicht unterstützt.

## Beispiel: VLC per HTTP steuern

- Mit [`vlc-http.yaml`](examples/vlc-http/vlc-http.yaml) sendet das Host-Modul Befehle direkt an VLC auf dem Laptop.
- USB dient nur für Strom, Flashen und Logs.
- Erweiterungsmodul, Home Assistant und USB-HID sind nicht nötig.

**Bedienung**

- **Drehregler** im Uhrzeigersinn / gegen den Uhrzeigersinn: **VLC-Lautstärke** um ca. 5 Prozentpunkte erhöhen / senken.
- **H1:** aktueller Titel (oder Dateiname) mit verstrichener Zeit, plus Gesamtdauer, falls VLC eine meldet.
  - Bei Streams ohne Zeitangabe zählt die Tastatur die Wiedergabezeit selbst ab Titelwechsel bzw. Start.
  - Die Anzeige aktualisiert sich auch bei Änderungen direkt in VLC.
  - Lange Titel werden gekürzt.
- **H2:** vorheriger Titel.
- **H3:** nächster Titel.
- **H4:** Wiedergabe stoppen oder aus dem Stopp-Zustand starten. Das Symbol auf H4 folgt dem VLC-Status.
- **Untertitel** schaltet die Tastatur bei jedem neuen Playlist-Eintrag ab (`subtitle_track&val=-1`). Wer sie danach in VLC wieder einschaltet, behält sie bis zum nächsten Eintrag.

**Playlist-Auswahl**

- Ein Druck auf **H1** lädt die VLC-Playlist und zeigt fünf Einträge pro Seite auf H1.
- Der laufende Eintrag ist vorausgewählt und grün.
- H1 und der Drehregler leuchten dabei orange.
- **Drehen** wählt einen Eintrag (am Ende geht es vorn weiter).
- **H2/H3** blättern eine Seite zurück/vor.
- Ein **Druck auf den Drehregler** startet den Eintrag.
- Ein weiterer Druck auf H1 oder 30 Sekunden ohne Bedienung schließen die Liste.
- Auch große Playlists (getestet mit ~2500 Einträgen / 600 kB JSON) werden blockweise gelesen und kompakt im PSRAM abgelegt ([`vlc_playlist.h`](examples/vlc-http/vlc_playlist.h)).
- Titel und Einträge nutzen Montserrat mit lateinischem Zeichensatz. Umlaute und Akzente werden also angezeigt.

**Helligkeit und Abschalten**

- Unter `http://t-keyboard-vlc.local/` lassen sich die **Displayhelligkeit** und die **gedimmte Helligkeit** einstellen. Beide Werte bleiben nach einem Neustart erhalten.
- **Dimmen:** Nach einer Minute ohne Tastendruck oder Drehbewegung sinkt die Hintergrundbeleuchtung auf „Helligkeit gedimmt“ (Standard 25 % der eingestellten, wahrgenommenen Helligkeit). Die nächste Bedienung stellt die eingestellte Helligkeit wieder her.
- **Abschalten:** Nach zehn Minuten im Stopp-Zustand geht die Hintergrundbeleuchtung aus.
- **Wecken:** Ein Druck auf eine Host-Taste oder den Drehregler weckt sie mit der letzten Helligkeit, ohne dabei einen VLC-Befehl zu senden.

**Tasten-LEDs**

- H1: grün bei Wiedergabe, gelb bei Pause.
- H2/H3: leuchten gedimmt cyan, solange VLC erreichbar ist, und blitzen beim Drücken hell auf.
- H4: leuchtet passend zum Symbol grün oder korallrot.
- Drehregler: leuchtet beim Drehen oder Drücken kurz warmweiß.
- Bei ausgeschalteter Hintergrundbeleuchtung bleiben die LEDs aus.

**Einrichtung**

1. VLC-Web-Interface aktivieren:
   1. In VLC **Werkzeuge → Einstellungen → Einstellungen anzeigen: Alle** öffnen.
   2. Unter **Interface → Hauptinterfaces** das **Web**-Interface aktivieren.
   3. Unter **Hauptinterfaces → Lua → Lua-HTTP** ein eigenes Passwort setzen.
   4. Speichern, VLC vollständig neu starten und mindestens zwei Titel in die Playlist laden.
2. Im Browser auf dem Laptop `http://127.0.0.1:8080/requests/status.json` öffnen. Im Anmeldedialog:
   - **Benutzername:** Feld leer lassen. Du brauchst weder ein VLC-Konto noch deinen Laptop-Benutzernamen.
   - **Passwort:** Das in Schritt 1 gesetzte Lua-HTTP-Passwort eingeben.

   Wenn der Browser JSON anzeigt, läuft die Schnittstelle. Laptop und Tastatur müssen im selben erreichbaren LAN sein. Falls die Firewall den Zugriff blockiert, TCP-Port 8080 nur für die Tastatur oder das vertrauenswürdige lokale Netz freigeben.
3. In `examples/vlc-http/secrets.yaml` folgende Werte eintragen und die Beispiele ersetzen. `vlc_base_url` ist die **LAN-Adresse des Laptops**, ohne abschließenden Schrägstrich – nicht `localhost`.

   ```yaml
   wifi_ssid: "Mein WLAN"
   wifi_password: "Mein WLAN-Passwort"
   vlc_base_url: "http://192.168.1.50:8080"
   vlc_authorization: "Basic HIER_BASE64_EINTRAGEN"
   ota_password: "ein-langes-zufälliges-Passwort"
   ```

   `ota_password` schützt Firmware-Updates über WLAN; ein beliebiges langes Zufallspasswort genügt, z. B. aus `openssl rand -base64 24`.

   Für die letzte Zeile in Bash den folgenden Block ausführen, das VLC-Passwort verdeckt eingeben und die gesamte ausgegebene Zeile als Wert für `vlc_authorization` verwenden. Der Doppelpunkt vor dem Passwort steht für den leeren Benutzernamen (`:Passwort`):

   ```bash
   read -r -s -p 'VLC-Passwort: ' vlc_password
   printf '\nBasic '
   printf ':%s' "$vlc_password" | base64 | tr -d '\n'
   printf '\n'
   unset vlc_password
   ```

   **Nur im vertrauenswürdigen LAN verwenden.** Base64 verschlüsselt das Passwort nicht; HTTP überträgt es unverschlüsselt. Port 8080 nicht ins Internet weiterleiten. Die Secrets-Datei nicht einchecken oder teilen.
4. Tastatur per USB anschließen, dann flashen und die Logs geöffnet lassen:

   ```bash
   esphome run examples/vlc-http/vlc-http.yaml
   ```

   Nach dem ersten USB-Flash sind weitere Updates per WLAN möglich, ohne Kabel:

   ```bash
   esphome run examples/vlc-http/vlc-http.yaml --device t-keyboard-vlc.local
   ```

   VLC kann im Hintergrund laufen. Zum Testen einen Titel starten, am Knopf drehen, mit H3 und H2 den Titel wechseln und mit H4 stoppen. `HTTP 401` weist auf fehlende oder falsche Zugangsdaten hin; bei einem Verbindungsfehler LAN-Adresse, Firewall und Web-Interface prüfen.

## Beispiel: Bedienpanel mit Medien, Zuhause, Spielen und Arbeit

[`media-menu.yaml`](examples/media-menu/media-menu.yaml) ist ein Bedienpanel mit einem Konzept für zwei Einsätze:

- **Familie:** nur mit dem Host-Modul (Medien, Home Assistant, Spiele).
- **Büro:** mit Erweiterungsmodul. Alles vom Host plus die fünf wichtigsten Aktionen der Ansicht auf E1–E5, siehe [unten](#mit-erweiterungsmodul-e1e5).

### Bedienregeln

Überall gelten dieselben Regeln:

- **H1–H4** öffnen bzw. lösen aus, was ihr Display zeigt.
- **Drehregler drehen** ändert den Wert der Ansicht (Lautstärke, Helligkeit, Listeneintrag, Timer).
- **Drehregler-Symbol** (`mdi:knob`) zeigt, was der Drehregler gerade steuert:
  - Blau oben rechts auf der Kachel, z. B. Lautstärke, Licht, Timer, Ladegrenze oder Quiz-Kategorie.
  - Schwarz am Ende der markierten Listenzeile; der Text endet davor.
  - Grau auf einer Kachel, die der Drehregler steuern kann, solange er gerade eine offene Liste steuert.
- **Ein Druck auf den Drehregler führt zur vorherigen Ansicht, Halten zurück zum Hauptmenü.**
- **Farbe je Bereich** (Symbole und Tasten-LEDs):
  - Medien blau
  - Zuhause gelb-orange
  - Spiele lila
  - Arbeit grün

**Druckanzeigen**

- Sie liegen unten mittig, unter dem orangen Strich auf der Tastenkappe, und sind genauso lang.
- **Grauer Strich:** Die Taste kann kurz gedrückt werden. Beim Drücken leuchtet er kurz weiß.
- **Graue Punkte** links und rechts davon bis in die unteren Ecken: Die Taste kann auch lang gedrückt werden.
- Der Fortschrittsrahmen (Timer, Lautstärke usw.) läuft mit etwas Abstand links, oben und rechts am Rand entlang. Zusammen mit dem Strich ergibt das einen abgerundeten Rahmen.
- Die Displays E1–E5 des Erweiterungsmoduls zeigen den Strich genauso.
- **Ohne Markierung** hat die Taste gerade keine Funktion.
- **Punkte statt Strich:** Blättert eine Taste durch eine feste Zahl von Ansichten, zeigt sie mittig einen kleinen Punkt pro Ansicht. Der aktuelle ist farbig.
  - Beispiele: Wetter mit Innen und Vorhersagetagen, Modus in ABC und Zahlen, Auswahl in den Optionen.

**Langer Tastendruck**

- Tasten mit langem Tastendruck haben die gepunktete Verlängerung, z. B. H1 in BT-Control und Sonos, H4 in VLC während der Wiedergabe.
- Beim Halten wird der Strich weiß und wächst entlang der Punkte nach links und rechts bis in die Ecken.
- Ist er dort angekommen, ist der lange Tastendruck ausgelöst (nach 0,6 Sekunden, in den Optionen einstellbar).
- Wer vorher loslässt, löst die normale Funktion aus.

**Werte am Bildschirmrand** (links hoch, oben entlang, rechts runter)

- Helligkeit und Last in Zuhause
- Restzeit des Timers
- Wiedergabeposition in VLC und Sonos (Sonos zeigt beim Ändern kurz die Lautstärke in Blau)
- Wert der Einstellung in den Optionen
- **Lautstärke:** Beim Drehen in VLC und Sonos zeigt ein Bogen am Displayrand kurz die Lautstärke, rot bei Stummschaltung.

### Tastenbelegung

| Ebene | H1 | H2 | H3 | H4 | Drehregler drehen |
|---|---|---|---|---|---|
| 0 Hauptmenü | Medien | Zuhause (Badge: Waschmaschine) | Spiele | Arbeit; lang drücken: Optionen; bei Müll-Erinnerung: bestätigen | – |
| 1 Medien (Seite 1) | VLC | BT-Control | Sonos | IPTV | Seite wechseln |
| 1 Medien (Seite 2) | WSB | – | – | – | Seite wechseln |
| 2 VLC | Titel; öffnet die Playlist | vorheriger Titel | nächster Titel | Play/Pause; lang drücken: Stopp | Lautstärke |
| 2 BT-Control | vorheriger Titel; lang drücken: Geräteauswahl | Play/Pause | nächster Titel | Stummschalten | Lautstärke |
| 2 Sonos | Titel; öffnet die Quellen; lang drücken: Raumauswahl | vorheriger Titel | nächster Titel | Play/Pause | Lautstärke |
| 2 IPTV | Senderlogo, Sender und Sendung; lang drücken: Senderliste | vorheriger Sender (mit Namen) | nächster Sender (mit Namen) | Stummschalten | Lautstärke |
| 2 WSB | heutige und kommende CS-Matches; nächstes Match | Team A: Logo und Maprunden; +1, lang drücken: −1 | Team B: wie H2 | Map (Nummer, Name, Score); nächste Map | Match wählen |
| 1 Zuhause | Szenen (Liste; H1 aktiviert) | Licht an/aus; lang drücken: Licht wählen | Schalter an/aus; lang drücken: Schalter wählen; Waschmaschine fertig: quittieren | Wetter; Druck: Details | Helligkeit des Lichts |
| 1 Arbeit | Timer starten/pausieren; lang drücken: zurücksetzen | Uhr und nächster Termin; jeder Druck: nächste 10 Termine einzeln | Mikrofon stumm/an (systemweit, F20) | Zeiterfassung (Tätigkeit und Laufzeit); lang drücken: Copilot-Chats | Timer-Dauer |
| 2 Zeiterfassung | Tätigkeiten mit den Stunden von heute; nächste Tätigkeit | Start / Wechseln / Stopp der gewählten Tätigkeit | +0,5 h | −0,5 h | Tätigkeit wählen |
| 1 Optionen | Liste (der ausgewählte Eintrag läuft als Lauftext, wenn er zu lang ist); nächste Einstellung | Wert der Einstellung | weniger / aus | mehr / an; Aktion (zweimal drücken) | Einstellung wählen |
| 1 Spiele | ABC | Zahlen | Farben | Mehr | – |
| 2 Mehr | Reaktion | Simon | Quiz | Rekorde | – |
| 3 Reaktion / Simon | Spielfeld (jede Taste) | Spielfeld | Spielfeld | Spielfeld | – |
| 3 Quiz | Frage; Druck: neue Frage | Antwort 1 | Antwort 2 | Antwort 3 | Kategorie |
| 2 Auto (Zuhause, E5) | Akku und Reichweite | Laden an/aus (zweimal drücken) | Ladestrom | PV und Tibber-Netzbezug Winden (Stenkulla: Ladeziegel) | Ladestrom (6–32 A) |
| 2 ABC / Zahlen / Farben | Ergebnis; zieht das nächste | bisher gezogen | Modus (ABC: alle 26 / ohne Q, X, Y; Zahlen: 1–6 / 1–10 / 1–100) | neue Runde | – |
| 3 Geräteauswahl | Liste; verbindet den ausgewählten Eintrag | Neues Gerät koppeln (60 s) | Gerät entfernen (zweimal drücken) | Details zum Eintrag | Eintrag wählen |

### Medien

#### VLC

- Funktioniert wie im [VLC-Beispiel](#beispiel-vlc-per-http-steuern) und nutzt dieselben Secrets.
- **H4** pausiert bzw. setzt fort. Das Symbol zeigt Pause während der Wiedergabe, sonst Play.
- **H4 lang drücken** stoppt.
- **Ausnahmen in der Playlist:**
  - **H1** startet den ausgewählten Eintrag.
  - Der Druck auf den Drehregler schließt die Playlist (zurück zur VLC-Ansicht).
  - Zu lange Titel laufen beim ausgewählten Eintrag als Lauftext durch.
- Der VLC-Status wird nur abgefragt, solange die VLC-Ansicht offen ist.

#### BT-Control

- Meldet sich per Bluetooth LE als Tastatur „T-Keyboard“ (HID over GATT, nur Medientasten).
- Sendet die Tasten an den gekoppelten PC.
- **Koppeln** (einmalig):
  1. In den Bluetooth-Einstellungen des PCs „Gerät hinzufügen“ wählen.
  2. „T-Keyboard“ koppeln (ohne PIN).
  3. Danach verbindet sich der PC von selbst wieder.
- **Smartphones (Android)** funktionieren ebenso, auch nach einem Neustart der Tastatur.
  - Android leitet Play/Pause, Titelwechsel und Stummschalten nur an eine App weiter, die auf dem Handy selbst abspielt.
  - Bei Wiedergabe auf einem anderen Gerät (z. B. Sonos, Spotify Connect) wirkt nur die Lautstärke.
- **Anzeige:**
  - H1 zeigt den Namen des verbundenen PCs oder „nicht verbunden“.
  - Den Namen liest die Tastatur über die bestehende Verbindung beim PC aus.
  - Die Tasten leuchten blau, solange ein PC verbunden ist.
  - Ohne Verbindung blitzt die gedrückte Taste rot.
- **Play/Pause-LED:** leuchtet hell weiß, solange die Wiedergabe vermutlich läuft.
  - Der PC meldet über Bluetooth keinen Wiedergabestatus.
  - Die Tastatur zählt deshalb nur ihre eigenen Play/Pause-Drücke mit.
  - Nach dem Verbinden gilt „pausiert“.
  - Wird am PC selbst pausiert, stimmt die Anzeige bis zum nächsten Druck nicht.

#### Geräteauswahl

Öffnen: H1 in BT-Control lang drücken.

- Die Liste zeigt „Alle Geräte“ und die gekoppelten PCs.
  - `>` markiert die Wahl.
  - Grün ist der verbundene PC.
- **H1** wählt den Eintrag.
  - Danach darf sich nur dieser PC verbinden, ein anderer wird getrennt.
  - Bei „Alle Geräte“ darf sich jeder gekoppelte PC verbinden.
- **H2** öffnet für 60 Sekunden die Kopplung eines neuen PCs.
  - Ein verbundener PC wird dafür getrennt.
  - Bereits gekoppelte PCs werden in dieser Zeit abgewiesen.
- **H3** entfernt die Kopplung des ausgewählten PCs nach einem zweiten Druck.
- Die Auswahl und die Gerätenamen bleiben nach einem Neustart erhalten.
- **Einschränkung:** PCs mit wechselnder (privater) Bluetooth-Adresse lassen sich eventuell nicht einzeln wählen. Dann „Alle Geräte“ nutzen.

#### Sonos

- Steuert einen Sonos-Raum direkt über dessen UPnP-Schnittstelle (Port 1400) im LAN.
- Braucht weder Konto noch Home Assistant.
- **Raum wählen:**
  - Beim ersten Öffnen sucht die Tastatur die Lautsprecher per SSDP und zeigt die Räume.
  - **H1** wählt einen Raum. Die Wahl bleibt nach einem Neustart erhalten.
  - Raumwechsel: H1 lang drücken.
  - Ist der Raum nicht mehr erreichbar (z. B. neue IP-Adresse), sucht die Tastatur ihn erneut.
- **Steuerung:**
  - Befehle gehen an den Koordinator der Gruppe.
  - Der Drehregler ändert die Gruppenlautstärke. Sie wird 2 Sekunden lang angezeigt.
- **Anzeige auf H1:**
  - Raum, Titel und Interpret.
  - Bei Radio: den Song (falls der Sender ihn meldet), darunter den Sendernamen statt Stream-Adresse oder Dateiname.
  - Hinter dem Text erscheint gedimmt das Senderlogo bzw. das Cover.
- **Quellen** (Druck auf H1):
  - Der gerade laufende Eintrag ist vorausgewählt.
  - **H1** spielt den gewählten Eintrag.
  - **H2/H3** blättern.
  - Das Logo des markierten Eintrags erscheint im Hintergrund.
  - Oben stehen die Radiosender aus der YAML (Deutschlandfunk, SWR3, 1LIVE, hr3, HIT RADIO FFH, sunshine live, Radio TEDDY), darunter die Sonos-Favoriten.
- **Radiosender eintragen:**
  - Im `on_boot`-Block als `sonos::add_station("Name", "http://…", "http://…/logo.png")`.
  - Das Logo ist optional, PNG oder JPEG. Die Beispiele nutzen die TuneIn-Logos. Die Sonos-Favoriten bringen ihr Bild selbst mit.
  - Jede direkte MP3/AAC-Stream-Adresse funktioniert, am zuverlässigsten mit `http://`.
  - Sonos spielt sie ohne App und ohne Konto.
- **Sonos-Favoriten:**
  - Ausgeblendet werden Favoriten, die Sonos nur in der eigenen App öffnen kann. Das sind Verknüpfungen auf Ordner von Diensten wie den Sonos-Radio-Kategorien.
  - Einzelne Sender, Playlists oder Alben, die in der Sonos-App als Favorit gespeichert sind (z. B. eine Spotify-Playlist oder ein TuneIn-Sender), spielt die Tastatur ab.
  - In Spotify oder Sonos Radio blättern kann sie nicht. Diese Dienste sind nur über ihre Cloud-Anmeldung durchsuchbar.

#### IPTV

Nutzt die Fernbedienung von [IPTVnator](https://github.com/4gray/iptvnator).

**Einrichtung**

1. IPTVnator ab Version 0.26 verwenden.
2. In IPTVnator **Einstellungen → Remote** aktivieren (Port 8765).
3. Secret `iptvnator_base_url` setzen, z. B. `http://192.168.1.50:8765`.
4. Secret `iptv_xtream_url` für Senderliste, Logos und EPG setzen:
   - Format: `https://server/player_api.php?username=…&password=…&action=get_live_streams&category_id=…`
   - Die Kategorie-ID der in IPTVnator genutzten Gruppe steht in der Antwort von `action=get_live_categories`.

**Bedienung**

- **H1** zeigt Senderlogo, Sendername, laufende Sendung und deren Uhrzeit.
  - Der Fortschritt der Sendung läuft am Displayrand mit.
  - Der Status wird alle 2 Sekunden abgefragt.
  - Mit Logo (PNG, am besten hell auf transparentem Grund) ersetzt das Logo den Sendernamen. Die Sendung bekommt dann zwei Zeilen.
  - Fehlt der Titel in IPTVnators Status, nimmt H1 Sendung, Uhrzeit und Fortschritt aus dem eigenen EPG.
- **H2/H3** schalten einen Sender zurück/vor. Unter dem Pfeil steht der Name des Senders, auf den sie schalten.
- **Drehregler und H4:** Meldet der Player keine eigene Lautstärkesteuerung (`supportsVolume: false`), steuern sie per Bluetooth Lautstärke und Stummschaltung des PCs. BT-Control muss dafür verbunden sein.
- **H1 lang drücken** öffnet die Senderliste:
  - Der laufende Sender ist grün.
  - Der Drehregler wählt.
  - H2/H3 blättern um fünf (Pfeile links/rechts).
  - H1 schaltet um.
  - Ein Druck auf den Drehregler oder 30 Sekunden ohne Bedienung schließen sie.
- **Mit Erweiterungsmodul** zeigen E1–E5 die ersten fünf Sender bzw. die aktuelle Seite der Senderliste:
  - Oben der Name, darunter die laufende Sendung und direkt darunter klein die nächste (je höchstens zwei Zeilen).
  - Der Fortschritt der laufenden Sendung läuft am Displayrand mit.
  - Unten erscheint gedimmt das Senderlogo (nicht bei Logos mit undurchsichtigem Hintergrund).
  - Der laufende Sender ist grün, der markierte orange.

**Daten vom Xtream-Anbieter**

- **Senderliste:**
  - Senderliste und Logos liefert die IPTVnator-API nicht. Die Tastatur fragt sie deshalb direkt beim Xtream-Anbieter ab, für eine Kategorie.
  - Die Nummer `num` entspricht IPTVnators Kanalnummer.
  - Abruf beim Öffnen der Ansicht, höchstens alle 6 Stunden.
  - Zusätzlich auch ohne Öffnen der Ansicht: nach dem Start und alle 6 Stunden. Jeweils erst nach 10 Sekunden ohne Bedienung, weil die Senderliste noch im Hauptprogramm abgefragt wird.
- **EPG:**
  - Kommt pro Sender per `action=get_short_epg&limit=6` (die nächsten sechs Sendungen) vom selben Xtream-Anbieter.
  - Liegt für alle Sender der Kategorie im PSRAM.
  - Wird neu geholt nach 2 Stunden oder wenn keine nächste Sendung mehr bekannt ist.
  - Nach einem Fehler erneut nach 30 Minuten (sichtbare Sender nach 2 Minuten).
- **Logos:**
  - Die Tastatur lädt alle Logos einmal, verkleinert sie auf höchstens 100×48 Pixel und behält sie im PSRAM.
  - Ein Senderwechsel zeigt das Logo deshalb sofort.
  - Fehlende Logos (404) fragt sie nach 6 Stunden erneut an.
  - Bei anderen Fehlern nach 30 Minuten, beim Sender auf H1 nach einer Minute.
- **Abfragen im Hintergrund:**
  - Alle Abfragen laufen nacheinander in einer eigenen Task auf dem zweiten Prozessorkern.
  - Sie nutzen eine offen gehaltene HTTPS-Verbindung (Keep-alive).
  - Dort werden auch das JSON (nur Titel und Zeiten) und die PNGs dekodiert.
  - Die Bedienung blockieren sie dadurch nicht.
  - Reihenfolge: zuerst Logo und EPG des Senders auf H1, dann die Sender auf E1–E5, danach im Hintergrund alle anderen. Das gilt auch in anderen Ansichten, mit einer Abfrage pro Sekunde.
  - Beim Blättern stehen die Sendungen so meist schon bereit.
  - Die TLS-Puffer liegen per `CONFIG_MBEDTLS_EXTERNAL_MEM_ALLOC` im PSRAM.

#### WSB

Zeigt und setzt den Mapscore der Matches auf [wannspieltbig.de](https://wannspieltbig.de) (BIG-Matchticker).

- **Einstieg:** Medien → Drehregler auf Seite 2 → H1 (auch ohne Erweiterungsmodul; Drehknopf-Indikator und Seitenpunkte auf H1). Mit Erweiterungsmodul auch E5 auf der Medienseite.
- Das Hauptmenü-Icon von Medien zeigt Note, Fernseher und das goldene WSB-Scoreboard.
- **Abfrage:** `GET /api/match_upcoming/?game=cs&limit=50` alle 10 s in der WSB-Ansicht, alle 60 s auf Medien mit Erweiterungsmodul (E5), sonst gar nicht.
  - Abfragen und Score-Änderungen laufen in einem eigenen Task (Core 0, niedrige Priorität, Keep-Alive-Verbindung), damit der TLS-Handshake Tasten und Displays nicht blockiert.
  - Nur Counter-Strike (zusätzlich auf der Tastatur geprüft).
  - Die Liste zeigt die Matches von heute (auch beendete) und die kommenden, höchstens 10, nach Startzeit sortiert. Abgesagte fallen weg.
  - Voreingestellt ist das erste laufende Match und seine aktuelle Map, sonst das nächste kommende.
- **Anzeige:**
  - H1: Liste mit Teams und Startzeit; laufend: Serienstand rot, beendet: grau.
  - H2/H3: Teamlogo (PNG/JPEG; sonst Initialen) und Runden auf der gewählten Map.
  - H4: Map n/N, Mapname, Score und Status.
- **Score ändern:** nur bei Matches **ohne HLTV-ID**.
  - Mit HLTV-ID setzt der WSB_Proxy den Score, die Tastatur zeigt ihn dann nur an („HLTV: nur Anzeige“).
  - H2/H3 (E2/E4) kurz: +1, lang: −1. H2/H3 zeigen dafür unten ⊕ „kurz“ (grün) und ⊖ „lang“ (rot). Gesendet wird `PATCH /api/matchmap_update/<id>/` mit Basic Auth eines Staff-Users.
  - Die Änderung erscheint sofort und wird 20 s lang gegen ältere Serverdaten gehalten. Bei einem Fehler zeigt H4 „Fehler HTTP n“.
  - Achtung: Score-Änderungen können auf dem Server Tweets auslösen.
- **Einrichtung:** in `secrets.yaml`
  - `wsb_api_url`: `https://wannspieltbig.de/api`
  - `wsb_authorization`: `Basic <base64 von user:passwort>`, z. B. `echo -n 'user:passwort' | base64`

### Spiele

#### ABC, Zahlen und Farben

- **H1** zieht einen Zufallswert.
  - Gut eine Sekunde lang laufen zufällige Werte durch, die immer langsamer werden.
  - Dann rastet das Ergebnis mit einem kurzen Zoom ein.
  - H1 leuchtet währenddessen in wechselnden Farben.
- **H2** zeigt die bisher gezogenen Werte und einen Zähler.
- **H3** wechselt den Modus (startet eine neue Runde).
- **H4** startet eine neue Runde.
- Jedes Spiel behält seinen Verlauf, bis es neu gestartet wird.
- **ABC:**
  - Zieht Buchstaben ohne Wiederholung, z. B. für „Stadt, Land, Fluss“.
  - Wahlweise ohne Q, X und Y.
  - Sind alle gezogen, beginnt die nächste Runde automatisch.
- **Zahlen:**
  - Würfelt mit Wiederholung im Bereich 1–6, 1–10 oder 1–100.
  - H2 zeigt die letzten Würfe, den neuesten zuerst.
- **Farben:**
  - Zieht eine von sechs Farben (Rot, Gelb, Grün, Blau, Orange, Lila).
  - H1 füllt sich mit der Farbe und zeigt ihren Namen. Die LED von H1 leuchtet passend.
  - Dieselbe Farbe kommt nie zweimal hintereinander.

#### Mehr: Reaktion, Simon und Quiz

- **Mehr** (H4 in Spiele, [`arcade.h`](examples/media-menu/arcade.h)) enthält drei Spiele für H1–H4.
- Der Drehreglerknopf geht zurück.
- H4 der Auswahl zeigt die Rekorde (nur bis zum nächsten Neustart).
- **Reaktion:**
  - Eine Taste drücken.
  - Nach 1,5–4 Sekunden leuchtet eine zufällige Taste grün (Display und LED).
  - Wer sie trifft, sieht seine Reaktionszeit in ms und den Rekord.
  - Zu früh oder die falsche Taste: Das Display wird rot.
- **Simon:**
  - Farben: H1 rot, H2 gelb, H3 grün, H4 blau.
  - Die Tastatur spielt eine Folge vor (Display und LED leuchten auf), man drückt sie nach.
  - Jede Runde kommt eine Farbe dazu, und das Tempo zieht an.
  - Ein Fehler beendet das Spiel mit Länge und Rekord. Jede Taste startet neu.
- **Reaktion und Simon mit Erweiterungsmodul:**
  - Beide spielen auf allen neun Tasten.
  - Simon-Farben: E1 orange, E2 lila, E3 türkis, E4 pink, E5 weiß.
  - Wird das Modul im Spiel an- oder abgesteckt, beginnt das Spiel neu.
- **Quiz** für Kinder:
  - H1 stellt die Frage, H2–H4 sind die Antworten.
  - Richtig wird grün, falsch rot (die richtige grün).
  - Nach gut einer Sekunde kommt die nächste Frage.
  - Oben auf H1 steht der Punktestand.
  - Der Drehregler wechselt die Kategorie:
    - Rechnen bis 10, 20 oder 100 (Plus und Minus)
    - Anlaut (Bild, welcher Anfangsbuchstabe?)
    - Buchstabe (welches Bild beginnt mit dem Buchstaben?)
    - Farben (welche Farbe ist das?)
    - Uhrzeit (analoge Uhr, volle und halbe Stunden)
  - Die Bilder stammen aus den Material Design Icons, z. B. Apfel, Hund, Katze, Fisch, Rakete oder Zug.
  - Mit Erweiterungsmodul zeigen E1–E5 die letzten fünf Antworten (neueste auf E1):
    - grün „Richtig“ bzw. rot „Falsch“ mit der Lösung (z. B. „7+3=10“, „15:30“)
    - bei Anlaut und Buchstabe das Bild in Grün oder Rot mit dem Buchstaben
    - die LEDs leuchten passend

### Zuhause

#### Standorte und Einträge

- Zuhause schaltet Szenen, Lichter und Schalter in Home Assistant, und zwar die des aktuellen **Standorts** (Stenkulla oder Winden).
- **Standortanzeige:**
  - Oben auf H1.
  - Im Hauptmenü als kleine Fahne oben rechts auf Zuhause: Schweden bzw. Deutschland.
- **Standortwahl:**
  - Automatisch nach dem WLAN-Namen (Substitutionen `site_stenkulla_ssids`, `site_winden_ssids`).
  - In einem unbekannten WLAN bleibt der letzte.
  - In den Optionen unter „Standort“ fest einstellbar (Auto, Stenkulla, Winden).
- **Einträge** stehen im `on_boot`-Block:
  - `home::add(home::STENKULLA|WINDEN, home::SCENE|LIGHT|SWITCH, "entity_id", "Name", favorit)`
  - Als Szene gehen auch Skripte, als Schalter auch `input_boolean`.
  - Bei Steckdosen mit Leistungsmessung kommt der Leistungssensor (in W) als letztes Argument dazu.
  - Eigene Symbole statt Stecker/Glühbirne: `home::set_icons("entity_id", an, aus)` mit MDI-Codepoints (z. B. Abwesenheit: `home-export-outline` / `home-account`). Die Glyphen gehören auch in `mdi_52` und `mdi_64`.
- Zustand und Helligkeit kommen live aus Home Assistant.
- **Zwei Home-Assistant-Instanzen:**
  - Sind beide verbunden, gehen die Aktionen nur an die des Standorts.
  - Stenkulla erkennt die Tastatur an der Adresse (`ha_stenkulla_peers`). Jede andere Verbindung zählt als Winden.
  - Kennen beide dieselbe Entity-ID (z. B. eine veraltete, gespiegelte Kopie), überschreibt deren „unavailable“ keinen echten Zustand.
- Ohne Home Assistant funktioniert alles andere. Zuhause zeigt dann unbekannte Zustände.

#### Lichter und Schalter (H2, H3)

- **Anzeige am Bildschirmrand** von H2 und H3 (links hoch, oben entlang, rechts runter):
  - Helligkeit des Lichts bzw. Last der Steckdose (grün, bezogen auf 3,7 kW).
  - Schalter ohne Messung haben im eingeschalteten Zustand eine volle Anzeige.
- **Steckdosen mit Leistungsmessung:** H3 zeigt im eingeschalteten Zustand statt „an“ die Leistung, so wie Lichter ihre Helligkeit.
  - Unter 1 kW in W, sonst in kW.
- **Steckdosen (`switch.*`) schalten erst nach Bestätigung:**
  1. Der erste Druck (H3 oder Favorit auf dem Erweiterungsmodul) zeigt „an?“ bzw. „aus?“.
  2. Ein zweiter Druck innerhalb von 3 Sekunden schaltet.

#### Wetter (H4)

- Substitutionen: `weather_stenkulla`, `weather_winden`.
- **Kachel:**
  - Hintergrund mit Farbverlauf.
  - Symbol aus mehreren farbigen Ebenen je nach Wetterlage (`home::weather_art`).
  - Standort, Temperatur sowie Höchst-/Tiefstwert und Zustand des Tages.
- **Jeder weitere Druck blättert weiter:**
  1. Innen: Innentemperatur groß, darunter Außentemperatur und Wind. Die Innentemperatur kommt aus `indoor_stenkulla` bzw. `indoor_winden`.
  2. Vorhersage für die nächsten fünf Tage, ein Tag pro Ansicht (Wochentag, Höchst- und Tiefstwert, Niederschlag).
  3. Danach wieder die aktuelle Ansicht.
- Nach 15 Sekunden ohne Druck geht es von selbst zurück.
- **Vorhersage:**
  - Die Tastatur holt sie alle 30 Minuten per `weather.get_forecasts` vom Home Assistant des Standorts.
  - Nach einem Fehler nach 2 Minuten erneut.
  - Braucht Home Assistant 2025.10 oder neuer.

#### Auto (E5)

- Mit Erweiterungsmodul zeigt Zuhause auf E5 Akkustand (auch als Rand) und Ladezustand des Autos (`car_*`).
- Ein Druck öffnet die Detailansicht:
  - Akku und Reichweite
  - Laden an/aus mit Bestätigung (H2 zweimal)
  - Ladestrom per Drehregler (wird nach 1,5 Sekunden ohne Drehen gesetzt)
  - PV-Leistung und Netzbezug über Tibber in Winden (`pv_power`, `grid_power`)
- Die Daten des Autos kommen vom Home Assistant in Winden, in Stenkulla über den WireGuard-Tunnel.
- **In Stenkulla** lädt das Auto am Ladeziegel:
  - Ladeleistung und H4 kommen dann von dessen Messsteckdose (`car_plug_stenkulla`).
  - Über 100 W gilt als „lädt“.

#### Waschmaschine

Twättstuga Stenkulla.

- **Erkennung:**
  - Home Assistant erkennt den Waschgang an der Leistung der Messsteckdose (`sensor.nous_a1t_stenkulla_002_power`).
  - Eingeschaltet zieht die Maschine etwa 12 W.
  - Am Programmende schaltet sie sich selbst ab (0 W).
- **Während des Waschgangs:**
  - H3 in Zuhause zeigt die Maschine automatisch: blaues Waschmaschinen-Symbol, darunter die Restzeit und den Fortschritt als Rand.
  - Die Restzeit steht als Stunden:Minuten da, oder „gleich“, wenn die gelernte Dauer überschritten ist.
  - Im Hauptmenü steht auf Zuhause oben links ein blaues Badge mit der Restzeit.
  - Die Restzeit rechnet die Tastatur selbst aus Startzeit und gelernter Dauer (`home::set_washer` im `on_boot`-Block).
- **Wäsche fertig:**
  - Badge und H3 werden grün.
  - Die LED von Zuhause (Hauptmenü) bzw. H3 atmet grün.
- **Quittieren:**
  - Ein Druck auf H3 quittiert (Wäsche ausgeräumt).
  - H3 zeigt dann 3 Sekunden lang „ausgeräumt“ (grün).
  - In dieser Zeit ignoriert H3 weitere Drücke. So schaltet ein zweiter Druck nicht versehentlich die Steckdose der Waschmaschine.
  - Das Quittieren schaltet die Steckdose nie.

**Einrichtung in Home Assistant**

1. Diese Helfer anlegen:

   | Helfer | Zweck |
   |---|---|
   | `timer.waschmaschine` | Restzeit in Home Assistant (Wiederherstellen nach Neustart an) |
   | `input_number.waschmaschine_dauer` | gelernte Dauer in Minuten (20–300) |
   | `input_datetime.waschmaschine_start` | Start (Datum und Uhrzeit) |
   | `input_boolean.waschmaschine_lauft` | läuft |
   | `input_boolean.waschmaschine_fertig` | fertig, bis quittiert |

2. Diese zwei Automationen anlegen:

   ```yaml
   - id: waschmaschine_start
     alias: Waschmaschine Start
     triggers:
       - trigger: numeric_state
         entity_id: sensor.nous_a1t_stenkulla_002_power
         above: 3
         for: { seconds: 30 }
     conditions:
       - condition: state
         entity_id: input_boolean.waschmaschine_lauft
         state: "off"
     actions:
       - action: input_datetime.set_datetime
         target: { entity_id: input_datetime.waschmaschine_start }
         data: { timestamp: "{{ now().timestamp() - 30 }}" }
       - action: input_boolean.turn_on
         target: { entity_id: input_boolean.waschmaschine_lauft }
       - action: input_boolean.turn_off
         target: { entity_id: input_boolean.waschmaschine_fertig }
       - action: timer.start
         target: { entity_id: timer.waschmaschine }
         data:
           duration: "{{ (states('input_number.waschmaschine_dauer') | float(151) * 60 - 30) | int | timestamp_custom('%H:%M:%S', false) }}"
   - id: waschmaschine_ende
     alias: Waschmaschine fertig
     triggers:
       - trigger: numeric_state
         entity_id: sensor.nous_a1t_stenkulla_002_power
         below: 2
         for: { minutes: 1 }
     conditions:
       - condition: state
         entity_id: input_boolean.waschmaschine_lauft
         state: "on"
     actions:
       - variables:
           minutes: "{{ ((now().timestamp() - state_attr('input_datetime.waschmaschine_start', 'timestamp') | float(0)) / 60 - 1) | round(0) | int }}"
       - action: input_boolean.turn_off
         target: { entity_id: input_boolean.waschmaschine_lauft }
       - action: timer.cancel
         target: { entity_id: timer.waschmaschine }
       - if: "{{ minutes >= 10 }}"
         then:
           - action: input_boolean.turn_on
             target: { entity_id: input_boolean.waschmaschine_fertig }
       # Gleitender Mittelwert der Dauer
       - if: "{{ 20 <= minutes <= 300 }}"
         then:
           - action: input_number.set_value
             target: { entity_id: input_number.waschmaschine_dauer }
             data:
               value: "{{ (states('input_number.waschmaschine_dauer') | float(minutes) * 0.6 + minutes * 0.4) | round(0) }}"
   ```

### Erinnerungen und Meldungen

#### Müll-Erinnerung

- **Zeitraum:** ab 16 Uhr am Vortag bis 10 Uhr am Abholtag.
- **Anzeige:** H4 im Hauptmenü zeigt die Tonnen aus dem Müll-Kalender des aktuellen Standorts in ihren Farben:
  - Rest grau
  - Bio/Lebensmittelabfall braun
  - Papier blau
  - Gelber Sack/Wertstoffe gelb
  - Glas grün
- Die LED atmet.
- Ein Druck auf H4 bestätigt (bis zum Neustart).
- **Kalender:**
  - Winden nutzt die `waste_collection_schedule`-Kalender, Stenkulla `waste_stenkulla` (Västervik Miljö & Energi).
  - Jeder Müllkalender wird nur beim Home Assistant seines Standorts abgefragt (`calendar::add(..., calendar::LISTED, STENKULLA, true)`) und erinnert nur dort.
  - In Arbeit erscheinen beide Müllkalender an beiden Standorten (`calendar::add(..., true, true)`).
  - Termine aus Stenkulla beginnen mit einer kleinen Schwedenfahne. Termine aus Winden haben keinen Zusatz.
  - Die Fahne ist ein Bild-Zeichen (U+E000), das `media_menu::install_flag_glyph` beim Start in die Textschriften einhängt.

#### Geburtstag

- Hat jemand laut `birthday_calendar` Geburtstag, regnet ab 7 Uhr einmal Konfetti über alle Displays.
- H1 zeigt eine Karte mit Torte und Namen.
- Ein Tastendruck beendet die Animation.

#### Türklingel (Winden)

- Klingelt es (`doorbell_sensor`):
  - Das Display geht an.
  - Alle LEDs blinken orange.
  - H2/H3 zeigen das Bild von `doorbell_camera`. Es wird alle 3 Sekunden neu geladen, über `ha_winden_url` mit dem Kamera-Token aus Home Assistant.
- Nach 30 Sekunden oder einem Tastendruck ist die Ansicht wieder weg.

#### Banner

- Text-Entity **Banner** (erscheint automatisch in Home Assistant): zeigt den Text in Großbuchstaben, ein Buchstabe pro Display (H1–H4, mit Erweiterungsmodul H1–E5).
  - Längere Texte erscheinen in Teilen von je 2 Sekunden, möglichst an Leerzeichen umbrochen. Umlaute bleiben, ß wird zu SS.
  - Emojis erscheinen als farbige Icons, z. B. ❤️ rot, 👍, 😀, 🎉, ☀️, 🚗. Unbekannte Emojis werden zu „?“ (Liste in `emoji.h`).
  - Auswahl **Banner-Animation** (auch in den Optionen): Sofort, Split-Flap (Zeichen wirbeln durch und rasten ein), Fallen, Zoom oder Einblenden. Die Displays starten nacheinander von oben nach unten.
  - Ein Tastendruck schließt das Banner und leert den Text. Solange es steht, schaltet das Display nicht ab.
- Auch per REST-API des Geräts setzbar, z. B. während eines Builds:

  ```bash
  curl -X POST -d "" "http://<gerät>/text/Banner/set?value=COMPILING"
  curl -X POST -d "" "http://<gerät>/text/Banner/set?value="   # ausblenden
  ```

### Arbeit

#### Timer (H1)

- Fortschrittsanzeige am Bildschirmrand.
- Der Drehregler stellt die Dauer ein.
- Farben: grün, in den letzten 2 Minuten rot, pausiert orange.
- Ist er abgelaufen, blinken die beiden LEDs der Timer-Taste abwechselnd rot.

#### Uhr und Termine (H2)

- H2 zeigt die Uhrzeit und den nächsten Termin aus `work_calendar`.
  - Heute mit Uhrzeit, sonst „morgen“, „übermorg.“, „in 3 T“.
  - Ein Beginn um 00:00 gilt als ganztägig.
- **Jeder Druck auf H2** blättert durch die nächsten 10 Termine aller Kalender aus `on_boot`.
  - Kalender eintragen: `calendar::add(entity, Name, Farbe)`, z. B. Arbeit, Familie, Charlotte und die Müllabfuhr.
  - Anzeige: Kalendername, Titel (zu lange Titel laufen durch), Tag und Uhrzeit.
  - Der aktuelle Ansichtspunkt unten hat die Farbe des jeweiligen Kalenders.
  - Mehrtägige laufende Einträge (z. B. Ferien) heißen „läuft“.
  - Nach 15 s geht es zurück zur Uhr.
- **Abruf der Termine:**
  - Per `calendar.get_events`, 60 Tage voraus.
  - Sobald sich ein Home Assistant verbindet, alle 15 Minuten und bei jeder Änderung des nächsten Termins.
  - Von dem Home Assistant, der die Kalender kennt. Die Integration braucht dafür die Erlaubnis für Aktionen (siehe [Home Assistant verbinden](#home-assistant-verbinden)).
  - Jede Antwort ersetzt nur die Termine der Kalender dieses Home Assistant.
  - Die Termine liegen zusätzlich im Flash. So sind sie nach einem Neustart sofort da, auch wenn sich der Home Assistant in Winden erst nach einigen Sekunden über den Tunnel verbindet.

#### Mikrofon (H3)

- Schaltet das Mikrofon des PCs systemweit stumm und wieder an.
- Läuft per Bluetooth. Der PC ist wie bei BT-Control gekoppelt.
- Die Tastatur sendet F20. Linux versteht das als Mikrofon-Stumm-Taste (XF86AudioMicMute).
- KDE Plasma (z. B. CachyOS) nutzt sie standardmäßig für alle Mikrofone.
- Den Zustand kennt die Tastatur nicht.
- Wer die Tastatur vor dieser Änderung gekoppelt hat, muss sie eventuell neu koppeln. Der PC speichert die alte Tastenbeschreibung (nur bis 0x65) zwischen.

#### Zeiterfassung (H4)

- **Arbeit H4:** zeigt die laufende Tätigkeit mit Laufzeit („Boels 1:23“) oder „aus“.
  - Kurz drücken öffnet die Zeiterfassung, lang drücken die Copilot-Ansicht (siehe [Copilot-Chats](#copilot-chats)).
- **Ansicht Zeiterfassung:**
  - **H1:** Liste der Tätigkeiten (Boels, Griep, B+L, Büro) mit den Stunden von heute und der Summe. Drehregler oder H1 bewegen den Cursor, es wird dabei nichts gesendet.
  - **H2:** bezieht sich auf die Tätigkeit am Cursor:
    - ▶ grün: starten
    - ⏹ rot: stoppen, wenn sie läuft (darunter die Laufzeit)
    - ⇄ weiß: wechseln, wenn eine andere läuft (bucht die bisherige)
    - ⌛ grau: wartet auf Home Assistant (höchstens 5 s); „HA unbekannt“, solange kein Zustand da ist
  - **H3 / H4:** +0,5 h / −0,5 h auf die Tätigkeit am Cursor (heute nicht unter 0).
  - **E1–E4:** je eine Tätigkeit mit Icon (▶/⏹/⇄/⌛) und den Stunden von heute als HH:MM:SS. Ein Druck startet, wechselt oder stoppt sie.
  - **E5:** Stunden heute und diese Woche.
  - Drehreglerknopf: zurück zu Arbeit.
- **Home Assistant (Winden)** bucht, die Tastatur zeigt nur an (Entities in den Substitutions `time_tracking_*`, Label `t_keyboard`):
  - `input_boolean.zeiterfassung` (an/aus), `input_select.zeiterfassung_tatigkeit` (Optionen wie in `time_tracking.h`), `input_datetime.zeiterfassung_start`
  - `input_number.zeiterfassung_<tätigkeit>_gesamt` (Stunden gesamt) und je ein Template-Sensor `sensor.zeiterfassung_<tätigkeit>` plus `sensor.zeiterfassung_summe`, weil Utility Meter einen Sensor als Quelle brauchen.
  - Utility Meter: `sensor.zeiterfassung_<tätigkeit>_heute`, `sensor.zeiterfassung_heute` (täglich) und `sensor.zeiterfassung_woche` (wöchentlich).
  - Skript `zeiterfassung_buchen` (Feld `taetigkeit`): bucht die Zeit seit dem Start auf die Tätigkeit und setzt den Start neu.
  - Skript `zeiterfassung_korrektur` (Felder `stunden`, optional `taetigkeit`; ohne die gewählte): bucht zuerst die laufende Zeit, dann die Korrektur.
  - Automation `zeiterfassung`: an → Start merken; aus → buchen; Tätigkeit wechselt, während sie läuft → auf die bisherige buchen.

#### Copilot-Chats

- **Dienst auf dem PC:** [`copilot-status/copilot_status.py`](examples/media-menu/copilot-status/copilot_status.py), nur Python-Standardbibliothek.
  - Liest den Zustand der GitHub-Copilot-Sitzungen aus `~/.copilot/session-state/`.
  - Erfasst Copilot CLI und das Agents-Fenster von VS Code, nicht das klassische Chat-Panel.
  - Liefert unter `/api/sessions` je Chat:
    - Name, Repository, Branch, Zustand mit Zeitpunkt, Modell und die Zahl der Schritte (Werkzeugaufrufe seit deiner letzten Nachricht).
    - Einen gekürzten Klartext (max. 400 Zeichen, ohne Markdown): die offene Rückfrage, die aktuelle Tätigkeit mit der letzten Zwischenmeldung oder den Anfang der letzten Antwort.
  - `--no-content` lässt den Text weg, dann gehen nur Metadaten raus.
- **Zustände:**
  - **wartet** (der Chat stellt eine Rückfrage): orange
  - **arbeitet**: blau
  - **fertig**: grün
- **Abfrage:** alle 5 Sekunden (Secret `copilot_status_url`, z. B. `http://192.168.1.127:8766`), Timeout 3 s.
  - Einzelne Fehlschläge behalten den letzten Stand. Erst nach 3 in Folge steht „nicht erreichbar“ da, dann wird seltener abgefragt.
- **Anzeigedauer:** Ein Chat erscheint, solange er in VS Code oder der Copilot CLI geöffnet ist (höchstens 8).
  - Fertige Chats blendet die Option **Fertige Chats** nach ihrer letzten Antwort aus (Nie, 5 min … 1 Tag, Standard 1 h).
  - Wartende und arbeitende Chats bleiben immer sichtbar.
- **Badge** auf der Arbeit-Kachel im Hauptmenü und auf der Zeiterfassung zeigt die Anzahl:
  - orange, wenn ein Chat wartet
  - sonst grün für neu fertige Chats
  - sonst blau für laufende
- **LED von H4:** pulsiert orange, wenn ein Chat wartet, und grün, wenn einer neu fertig ist.
- **Ansicht** (**Arbeit → H4 lang drücken**):
  - H1 fasst zusammen.
  - H2–H4 zeigen je einen Chat mit Zustand, Alter, Titel und Repository.
  - Die LEDs leuchten in der Farbe des Zustands.
  - Der Drehregler blättert, ein Druck darauf führt zurück.
  - **Mit Erweiterungsmodul** zeigen E1–E5 Details zum Chat auf H2:
    - E1: Zustand, Repository · Branch und Titel.
    - E2–E4: „Frage:“ (wartet), „Jetzt:“ (arbeitet) oder die letzte Antwort (fertig) als Fließtext über drei Kacheln.
    - E5: Modell, Alter des Zustands und Zahl der Schritte.
  - Das Öffnen quittiert die fertigen Chats.

**Einrichtung als systemd-User-Dienst** (`--allow` lässt nur diese Adressen zu):

- `--allow` nimmt IPs und Hostnamen, z. B. `t-keyboard-media.local,127.0.0.1`.
- Hostnamen werden jede Minute neu aufgelöst. Eine neue DHCP-Adresse der Tastatur braucht also keine Anpassung.

1. Skript und Service-Datei installieren.
2. Falls die Tastatur anders heißt: den Hostnamen in `ExecStart` (`--allow`) anpassen.
3. Dienst neu laden und starten.

   ```bash
   install -Dm644 examples/media-menu/copilot-status/copilot_status.py ~/.local/share/copilot-status/copilot_status.py
   install -Dm644 examples/media-menu/copilot-status/copilot-status.service ~/.config/systemd/user/copilot-status.service
   # ggf. Hostnamen in ExecStart (--allow) anpassen, dann:
   systemctl --user daemon-reload && systemctl --user enable --now copilot-status
   ```

4. Auf der Tastatur das Secret `copilot_status_url` setzen (siehe [Einrichtung](#einrichtung)).

### Optionen

Öffnen: H4 im Hauptmenü lang drücken.

**Einstellungen**

- **Displayhelligkeit:** 10–100 %
- **Gedimmte Helligkeit:** wird beim Ändern 2 Sekunden lang angezeigt
- **Dimmzeit:** 15 oder 30 Sekunden, 1, 2 oder 5 Minuten oder nie
- **Abschaltzeit des Displays:** 1, 5, 10 oder 30 Minuten oder nie
- **Nachtruhe:** aus, 22–6, 23–6, 0–6 oder 22–7 Uhr
  - In diesem Zeitraum dimmt das Display schon nach 15 Sekunden.
  - Es geht nach spätestens einer Minute aus, auch wenn die Abschaltzeit „nie“ ist.
- **Bildschirmschoner:** Aus (das Display wird beim Abschalten nur schwarz), Weiß/Schwarz, Ambient Tageszeit, Ambient Wetter (siehe [unten](#display-dimmen-und-bildschirmschoner))
- **Helligkeit der Tasten-LEDs:** 10–100 %
- **Tasten-LEDs beim Dimmen:** unverändert, mitgedimmt oder aus
  - In der Nachtruhe sind sie bei gedimmtem Display immer aus.
- **LED-Test:** siehe [unten](#led-test)
- **Zurück zum Hauptmenü:** aus oder nach 1, 5, 10 oder 30 Minuten ohne Bedienung
  - Nicht, während VLC, Sonos oder IPTV in ihrer Ansicht abspielen.
  - Nicht bei laufendem Arbeitszeit-Timer oder einer Klingel-/Erinnerungsanzeige.
- **Dauer des langen Tastendrucks:** kurz 400 ms, normal 600 ms, lang 900 ms
- **Fertige Chats:** blendet fertige [Copilot-Chats](#copilot-chats) nach Nie, 5, 15 oder 30 Minuten, 1, 2, 4 oder 8 Stunden oder 1 Tag aus (Standard 1 h)
- **Banner:** wie das [Banner](#banner) erscheint: Sofort, Split-Flap, Fallen, Zoom oder Einblenden (Standard Sofort)
- **Standort:** Auto, Stenkulla, Winden (siehe [Zuhause](#standorte-und-einträge))
- **Sonos-Raum vergessen:** Die Sonos-Ansicht sucht dann neu.
- **Geräteinfo:** verteilt auf H2–H4. H4 blättert durch vier Seiten:
  1. **Netzwerk:** WLAN-Name, Signalstärke als Balken mit Prozentangabe, dBm und Kanal, IP-Adresse mit Standort, Laufzeit mit dem Grund des letzten Starts.
  2. **System:** freier RAM (Minimum seit dem Start, freies PSRAM, Belegung am Bildschirmrand), CPU-Last gesamt und je Kern (über die FreeRTOS-Laufzeitstatistik), Takt und Chiptemperatur sowie ESPHome-, STM32-Firmware-Version und Build-Zeit.
  3. **Verbindungen:** die verbundenen Home Assistants, WireGuard-Tunnel samt letztem Handshake und Bluetooth-Host mit Zahl der gekoppelten Geräte.
  4. **Sonstiges:** Erweiterungsmodul und seine Firmware, Alter des letzten Kalender- und Wetterabrufs sowie MAC-Adresse und größter freier RAM-Block.
- **Neustart**

**Hinweise**

- „Sonos-Raum vergessen“ und „Neustart“ lösen erst beim zweiten Druck auf H4 innerhalb von 3 Sekunden aus.
- H1 zeigt die Seite der Optionsliste als Punkte.
- **Beschreibungen** der markierten Option:
  - Ohne Erweiterungsmodul: eine grüne Kurzbeschreibung unter dem Wert auf H2.
  - Mit Erweiterungsmodul:
    - E1: Name und aktueller Wert.
    - E2–E4: ausführliche Beschreibung als Fließtext, wortweise über die drei Kacheln umbrochen.
    - E5: Bedienung und Standardwert.
  - Die Texte stehen in `option_text()` in [`media_menu.h`](examples/media-menu/media_menu.h).
- Das Optionen-Menü ist in Grün, Schwarz und Weiß gehalten.
- Alle Einstellungen bleiben nach einem Neustart erhalten.
- Sie lassen sich auch im Web-Interface unter `http://t-keyboard-media.local/` ändern.

#### LED-Test

Öffnen: Optionen → LED-Test, H4 startet.

- **Bedienung:**
  - H1 bzw. der Drehregler wählt den Test.
  - H3/H4 ändern den Wert.
  - Der Drehreglerknopf kehrt zur Optionsliste zurück.
  - Der Test ignoriert die eingestellte LED-Helligkeit.
- **Tests:**
  - *Tastenfarben*: H1 rot, H2 grün, H3 blau, H4 weiß, Drehregler gelb.
  - *Einzel-LED*: schaltet eine der 14 LEDs des Host-Moduls (0–13) direkt weiß. Das geschieht unabhängig von der Tastenzuordnung des Treibers (Taste n = LEDs 3(n−1) und 3(n−1)+1). Das Display zeigt die erwartete Taste.
  - *Farbton* (in 30°-Schritten) und *Helligkeit* (1–100 %) gelten für alle Tasten.
  - *Werkstest 1/2* starten die eingebauten Testmuster der STM32-Firmware mit voller Helligkeit.
  - *Alle aus* schaltet alle LEDs ab.
- **STM32-Firmware V1:** *Tastenfarben* und *Farbton* zeigen die dann erwarteten Farben (warm = Orange, kalt = Weiß), siehe [Firmware-Update](docs/stm32-firmware-update.md).

### Display: Dimmen und Bildschirmschoner

- **Dimmen:** nach der eingestellten Dimmzeit ohne Bedienung (Standard: eine Minute).
- **Abschalten:** Die Hintergrundbeleuchtung geht nach der in den Optionen gewählten Zeit ohne Bedienung aus (Standard: zehn Minuten).
  - In der VLC-Ansicht nur, wenn VLC nicht spielt.
  - In der Sonos-Ansicht nur ohne Wiedergabe.
- **Wecken** wie im [VLC-Beispiel](#beispiel-vlc-per-http-steuern).
- **Bildschirmschoner „Weiß/Schwarz“:**
  - Gegen eingebrannte Symbole wechseln die Displays nach dem Abschalten 30 Sekunden lang vollflächig zwischen Weiß und Schwarz.
  - Danach bleiben sie schwarz, und LVGL zeichnet nicht mehr, bis die Beleuchtung wieder angeht.
- **Bildschirmschoner „Ambient“:**
  - Langsame Farbverläufe wandern über alle Displays, dazu klein die Uhrzeit.
  - Die LEDs atmen mit.
  - „Tageszeit“ nimmt Farben von Morgenrot bis Nachtblau.
  - „Wetter“ nimmt die Farben der aktuellen Wetterlage.
  - Ambient läuft von 6 bis 23 Uhr, nachts geht das Display aus.
  - Der erste Tastendruck oder Dreh beendet Ambient nur.

### Schriften

- Zahlen und große Werte: [Outfit](https://fonts.google.com/specimen/Outfit)
- Beschriftungen: [Barlow Semi Condensed](https://fonts.google.com/specimen/Barlow+Semi+Condensed)
- Beide kommen von Google Fonts und werden beim Kompilieren geladen.
- Symbole: Material Design Icons

### Einrichtung

1. `examples/media-menu/secrets.yaml` mit denselben Werten wie für das [VLC-Beispiel](#beispiel-vlc-per-http-steuern) anlegen.
2. Die Datei ergänzen um:
   - `api_encryption_key`: 32 Byte Base64, z. B. `openssl rand -base64 32`
   - `wireguard_private_key`: siehe [WireGuard](#wireguard-optional)
   - `wifi_winden_ssid` und `wifi_winden_password`: zweites WLAN (die Tastatur verbindet sich mit dem erreichbaren)
   - `iptvnator_base_url` und `iptv_xtream_url`: für [IPTV](#iptv)
   - `copilot_status_url`: für die [Copilot-Chats](#copilot-chats)
   - `wsb_api_url` und `wsb_authorization`: für [WSB](#wsb)
3. Sicherstellen, dass `examples/media-menu/` und `examples/vlc-http/` nebeneinander liegen. Die Playlist-Auswertung bindet das Beispiel aus [`vlc_playlist.h`](examples/vlc-http/vlc_playlist.h) ein.
4. Flashen:

   ```bash
   esphome run examples/media-menu/media-menu.yaml
   ```

5. Weitere Updates per OTA: Der Gerätename ist `t-keyboard-media`, OTA-Updates gehen daher an `t-keyboard-media.local`.

#### ESPHome Builder (Wrapper)

- Statt der großen YAML liegt im ESPHome Builder (Home-Assistant-Add-on) nur ein kleiner Wrapper: [`wrapper.yaml`](examples/media-menu/wrapper.yaml).
- Der Wrapper holt `media-menu.yaml`, alle `*.h`-Dateien und die Komponenten per `packages:` von GitHub.
- Die `includes` werden relativ zum Paket aufgelöst, die Secrets aus der `secrets.yaml` neben dem Wrapper.
- Eigene Einstellungen stehen im Wrapper:
  - jede Substitution von `media-menu.yaml` lässt sich überschreiben;
  - jeder andere Schlüssel wird mit dem Paket zusammengeführt, z. B. `wifi: use_address: …` für OTA über WireGuard.
- Mit `ref:` lässt sich eine Version (Commit oder Tag) festhalten. `refresh: 1d` holt Änderungen höchstens einmal am Tag.

Einrichten:

1. `wrapper.yaml` in den ESPHome-Ordner kopieren und umbenennen, z. B. `t-keyboard-media.yaml`.
2. Die Einträge aus `secrets.yaml` (siehe oben) in die `secrets.yaml` des ESPHome Builders übernehmen.
3. Abweichende Substitutionen im Wrapper eintragen.
4. Im ESPHome Builder „Install“ wählen. Nach Änderungen im Repository vorher „Clean Build Files“ ausführen.

Der Gerätename bleibt `t-keyboard-media`. So erkennt Home Assistant die Tastatur als dasselbe Gerät.

#### Home Assistant verbinden

1. In der ESPHome-Integration „Gerät hinzufügen“ wählen.
2. Die Adresse der Tastatur und den `api_encryption_key` eingeben.
3. In den Optionen des Geräts „Allow the device to perform Home Assistant actions“ aktivieren. Sonst kann die Tastatur keine Szenen und Lichter schalten und keine Termine abrufen.

Mehrere Home-Assistant-Instanzen können sich gleichzeitig verbinden.

#### WireGuard (optional)

- Die Tastatur baut einen Tunnel zu einem WireGuard-Server auf (Block `wireguard:`). So erreicht sie eine Home-Assistant-Instanz an einem anderen Standort.
- Nur das Tunnelnetz (`peer_allowed_ips`) läuft durch den Tunnel. Alles andere bleibt im lokalen WLAN.
- Der Tunnel startet erst nach der Zeitsynchronisation (SNTP).

Einrichten:

1. Schlüssel erzeugen: `wg genkey | tee private.key | wg pubkey`
2. Den privaten Schlüssel als `wireguard_private_key` in `secrets.yaml` eintragen.
3. Den öffentlichen Schlüssel auf dem Server als `[Peer]` mit `AllowedIPs = <Tunnel-IP der Tastatur>/32` eintragen.
4. Auf dem Server das Weiterleiten zwischen den Peers aktivieren (IP-Forwarding).
5. Im Netz der anderen Home-Assistant-Instanz eine Route ins Tunnelnetz anlegen.

#### Bluetooth-Patch

- BT-Control meldet zwei HID-Reports (Medientasten und Tastatur). Beide haben die UUID `0x2A4D`.
- ESPHome 2026.12 ordnet das Anlegen einer Characteristic nur nach der UUID zu und stürzt damit beim Start ab.
- Das Beispiel lädt deshalb eine korrigierte Kopie von `esp32_ble_server` aus [`components/esp32_ble_server`](components/esp32_ble_server) (`external_components: components: [tkeyboard_s3_pro, esp32_ble_server]`).
- Nach dem Update auf zwei Reports muss der PC die Tastatur einmal entfernen und neu koppeln.

### Mit Erweiterungsmodul (E1–E5)

- Das Erweiterungsmodul ist optional und lässt sich im Betrieb an- und abstecken.
- Ohne Modul bleibt alles wie oben beschrieben.
- Beim Anstecken zeigen seine Displays sofort den Inhalt der aktuellen Ansicht.
- Die Bedienung über H1–H4 und den Drehregler ändert sich nicht. E1–E5 sind Abkürzungen und Zusatzfunktionen.

| Ansicht | E1 | E2 | E3 | E4 | E5 |
|---|---|---|---|---|---|
| Hauptmenü | Zuhause-Favorit 1 | Zuhause-Favorit 2 | Sonos Play/Pause | Timer starten/pausieren | Uhr und nächster Termin (öffnet Arbeit) |
| Medien | VLC: was läuft | BT-Control: Verbindung | Sonos: was läuft | IPTV: laufender Sender | WSB: Score des laufenden Matches (öffnet WSB) |
| WSB | Team A: Runden | Team A: +1, lang drücken: −1 | Map, Score und Serie; nächste Map | Team B: +1, lang drücken: −1 | Team B: Runden |
| VLC | −10 s | +10 s | Vollbild an/aus | Untertitel wechseln | Zufall an/aus (H2/H3 lang drücken: Playlist blättern, siehe unten) |
| BT-Control | Rücklauf | Vorlauf | Stopp | leiser | lauter |
| IPTV | Sender 1 (Name, Sendung, nächste Sendung) | Sender 2 | Sender 3 | Sender 4 | Sender 5 (bei offener Senderliste oder beim Blättern: die aktuelle Seite) |
| Sonos | Cover; lang drücken: Zufall an/aus | Titel; lang drücken: Wiederholen (aus / alle / Titel) | Interpret; lang drücken: Stumm an/aus | −15 s | +15 s |
| Zuhause | Favorit 1 | Favorit 2 | Favorit 3 | Favorit 4 | Auto (sonst Favorit 5) |
| Arbeit | Kalender 1 (z. B. Arbeit) | Kalender 2 (Familie) | Kalender 3 (Charlotte) | Kalender 4 (Müll) | PC sperren (Meta+L, Screen Lock) |
| Zeiterfassung | Boels: Start / Wechseln / Stopp, heute als HH:MM:SS | Griep | B+L | Büro | Stunden heute und diese Woche |
| ABC / Zahlen / Farben | vorheriger Wert | davor | … | … | fünftletzter Wert |
| Reaktion / Simon | Spielfeld | Spielfeld | Spielfeld | Spielfeld | Spielfeld |
| Quiz | letzte Antwort | davor | … | … | fünftletzte Antwort |
| Spiele, Mehr (Auswahl), Optionen, Geräteauswahl | – | – | – | – | – |

**Hauptmenü und Medien**

- E1/E2 schalten die ersten beiden Zuhause-Favoriten (`home::add(..., true)`).
- E3 pausiert Sonos.
- E4 startet den Timer: große Restzeit, darunter „läuft“, „Pause“ oder „fertig“.
- E5 öffnet Arbeit: große Uhrzeit, darunter klein „läuft“, „heute 14:30“ usw. und der Titel des nächsten Termins.
- Zu lange Beschriftungen unter Symbolen erscheinen in kleinerer Schrift. Reicht auch die nicht, laufen sie durch.
- In Medien öffnet ein Druck auf E1–E3 die jeweilige Ansicht.
- **Was läuft:**
  - Mit Erweiterungsmodul fragt die Ansicht Medien VLC und Sonos alle 2 Sekunden ab, solange sie antworten.
  - Ist VLC nicht erreichbar, erscheint „nicht erreichbar“. Die Abfrage ruht dann, bis die VLC-Ansicht VLC wieder erreicht.
  - Grund: Ein nicht erreichbarer VLC blockiert die Tastatur jeweils für das HTTP-Timeout.

**Zustandsfarben**

- **Grün:** eingeschaltete Funktionen (Vollbild, Zufall, Wiederholen).
- **Rot:** eine stummgeschaltete Sonos-Gruppe.
- **Grau:** Status unbekannt bzw. nicht verfügbar (z. B. Spulen bei Radiosendern, die Sonos nicht spulen kann).

**VLC und IPTV**

- **VLC Untertitel (E4):**
  - Schaltet per VLC-Hotkey zur nächsten Untertitelspur und nach der letzten wieder aus. Bei nur einer Spur also an/aus.
  - Neue Playlist-Einträge starten weiterhin ohne Untertitel.
- **Blättern:**
  - H3 lang drücken zeigt auf E1–E5 die nächsten fünf Einträge der Playlist bzw. Senderliste nach dem laufenden.
  - H2 lang drücken zeigt die fünf davor.
  - Weiteres Halten blättert um fünf weiter.
  - Wie bei anderen Tasten zeigen graue Punkte unten den langen Druck an. Der Balken unten füllt sich beim Halten.
  - Ein Druck auf E1–E5 spielt den Eintrag bzw. schaltet auf den Sender um (bei IPTV mit EPG). Der laufende ist grün.
  - Ein Druck auf den Drehregler oder 30 Sekunden ohne Bedienung kehren zur normalen Belegung zurück.
  - Ein kurzer Druck auf H2/H3 bleibt vorheriger/nächster Titel bzw. Sender.
  - VLC lädt dafür die Playlist beim ersten Blättern neu.
- **Positionsrahmen:** Über H2 und H3 läuft ein Rahmen (H2 links und oben, H3 oben und rechts), der die Position in der Playlist zeigt.
  - Er füllt sich weiß von unten links bis zum Ende der auf E1–E5 gezeigten Seite.
  - Ohne Blättern füllt er sich bis zum laufenden Eintrag (bei VLC erst, wenn die Playlist einmal geladen ist).

**Sonos**

- E1 zeigt das Cover bzw. Senderlogo, E2 den Titel, E3 den Interpreten.
- Die Kopfzeilen zeigen Zufall, Wiederholen und Stumm an. Diese Funktionen liegen auf dem langen Druck.
- **Spulen:** Sonos kann nur zu einer absoluten Position springen. Die Tastatur rechnet deshalb von der zuletzt abgefragten Position aus.

**BT-Control**

- Ob Rücklauf, Vorlauf und Stopp wirken, entscheidet der PC bzw. die abspielende App.
- Viele Player reagieren nur auf Play/Pause und Titelwechsel.

**Arbeit**

- **E1–E4** zeigen je einen Kalender mit dem nächsten Termin.
  - Zusammengefasst werden die Kalender mit gleichem Namen aus `calendar::add`, in der Reihenfolge des ersten Auftretens (z. B. alle Müllkalender zusammen).
  - Klein darunter steht „heute 14:30“, „läuft“ oder „in 17 T“, darunter der Titel über bis zu drei Zeilen.
  - Termine eines Kalenders mit gleichem Beginn und Ende (z. B. Bioabfall, Gelber Sack und Papier am selben Tag) stehen zusammen auf einer Ansicht, ein Titel pro Zeile.
  - Jeder Druck zeigt den nächsten Termin dieses Kalenders (Zähler im Kopf, z. B. „Müll 2/5“).
  - Ein langer Druck zeigt wieder den ersten. Der Balken unten füllt sich wie bei den Host-Tasten.
  - Unten zeigt ein Punkt pro Termin, wo man gerade ist. Der aktuelle Punkt leuchtet in der Kalenderfarbe (bei mehr als 12 Terminen anteilig).
  - Die LED leuchtet in der Kalenderfarbe, solange der Kalender Termine hat.
- **E5** sperrt den per Bluetooth verbundenen PC:
  - Meta+L (Standard unter Windows).
  - Zusätzlich die Medientaste „Bildschirm sperren“ (Consumer 0x19E, unter Linux `KEY_SCREENLOCK`). Damit sperrt KDE Plasma/CachyOS auch dann, wenn KWin Meta+L nicht annimmt.
  - Ohne Verbindung ist das Symbol grau.

**Spiele**

- E1 zeigt den Wert vor dem aktuellen auf H1, E5 den fünftletzten, jeweils mit seiner Nummer in der Runde.
- Bei Farben füllt sich das Display mit der Farbe, und die LED leuchtet passend.

**Technik**

- Die neun Displays liegen auf einer gemeinsamen LVGL-Fläche (128×1152, Host oben, Erweiterung darunter).
- LVGL zeichnet sie in einem Puffer im PSRAM. So wird jedes Display beim vollständigen Neuzeichnen nur einmal angewählt.

**Speicher**

- Der interne RAM ist der Engpass, nicht der PSRAM (8 MB).
- `CONFIG_SPIRAM_USE_MALLOC` mit Schwelle 4 kB:
  - Anforderungen über 4 kB landen automatisch im PSRAM, etwa große Strings, Listen und JSON.
  - Kleine Anforderungen bleiben im schnellen internen RAM.
  - 32 kB interner RAM bleiben für DMA und Treiber reserviert.
- Die Display-Puffer der Komponente legt diese ausdrücklich intern an, damit DMA schnell bleibt.
- **Sonos:** Die Antworten werden ohne `capture_response` über [`http_body.h`](examples/media-menu/http_body.h) in einen einzigen String gelesen, ohne vorab reservierten 64-kB-Puffer und ohne zweite Kopie.
- **Gemessen** auf der Seite „System“ nach Sonos und IPTV:
  - Frei: 65 → 86 kB.
  - Minimum: 36 → 39 kB.

## Beispiel: Arbeitsalltag (Menü mit Kategorien)

[`examples/daily-work/`](examples/daily-work/) ist ein vollständiges Bedienpult für Host + Erweiterungsmodul:

```
 Host (immer sichtbar)                         Erweiterung (Inhalt der gewählten Kategorie)
[H1 Home Assistant][H2 Tools][H3 Work][H4 Start/Zurück]   [E1][E2][E3][E4][E5]
```

| Ansicht | E1 | E2 | E3 | E4 | E5 |
|---|---|---|---|---|---|
| Start (nach dem Boot) | Uhrzeit | Timer | E-Auto | Energie | nächster Termin |
| Home Assistant 1/2 | Kameras | Automation | E-Auto › | Energie | Mehr › |
| Home Assistant 2/2 | Schalter | Leuchten | Szenen | – | ‹ Zurück |
| Tools | Uhrzeit | Rechner › | Timer › | Wecker | Termine |
| Work | E-Mails | Zeiterfassung | Teams Mute (HID) | Fokus 25 | Signatur (HID) |

**Bedienung**

- **Kategorie wählen:** H1–H3. Die Funktionen erscheinen auf E1–E5, die aktive Kategorie leuchtet dezent blau. Ein zweiter Druck oder H4 führt zurück zur Startseite. Taschenrechner = **H2, dann E2**.
- **Kacheln zeigen Live-Werte** (Uhrzeit, Akkustand, PV-Leistung, ungelesene Mails, Termin, an/aus). Ein Druck schaltet oder öffnet die Funktion.
- **Unteransichten** (mit ›) belegen E1–E5 neu, H4 führt zurück:
  - **E-Auto:** Akku (Ring), Leistung, Laden starten/stoppen, **Ladestrom per Drehgeber**, PV-Überschussladen.
  - **Timer:** Restzeit, Start/Pause, Reset, **Minuten per Drehgeber** bzw. +5, Fokus-25-Preset.
  - **Rechner:** **Zahl per Drehgeber**, E2 Operator (+ − × ÷), E3 „=“, E4 Löschen, E5 Schrittweite (±1/10/100/0,1).
- **Knopf drücken** = Hauptaktion der Ansicht (Laden an/aus, Timer Start/Pause, „=“, sonst Startseite). Die Taste, deren Wert der Drehgeber ändert, leuchtet blau.

**Benachrichtigungen per LED**

- **Ablauf am Beispiel E-Auto fertig geladen:**
  1. **H1 blinkt** (Home Assistant).
  2. Nach dem Druck auf H1 **blinkt E3** (E-Auto).
  3. Öffnest du die Funktion, ist die Meldung quittiert.
- Liegt die Funktion auf der zweiten HA-Seite, blinkt „Mehr ›“.
- Laufende Dinge pulsieren: der Timer, ein ladendes Auto.
- Eine aktive Zeiterfassung leuchtet grün.
- Der abgelaufene Timer blinkt rot.
- **Quellen der Benachrichtigungen:**
  - HA-Entitäten im YAML (`ev_charged`, neue Mails)
  - der Timer
  - beliebige HA-Automationen über die Aktion `notify_key`:

```yaml
# Home Assistant
automation:
  - alias: Paket angekommen -> Taste blinken lassen
    trigger:
      - platform: state
        entity_id: binary_sensor.paketbox
        to: "on"
    action:
      - action: esphome.t_keyboard_daily_notify_key
        data:
          item: cameras   # Schlüssel aus menu.h: ev, timer, mail, calendar, lights, ...
```

`clear_key` nimmt eine Meldung wieder zurück.

**Anpassen**

- In [`menu.h`](examples/daily-work/menu.h) legst du fest, welche Funktion auf welcher Taste liegt, dazu Namen, Icons ([Material Design Icons](https://pictogrammers.com/library/mdi/), Codepoint auch in die Glyphenliste von `mdi_40` eintragen) und LED-Farben.
- Die Entitäten trägst du unter `substitutions` ein. Neue Funktionen bekommen einen `case` im Skript `on_key` und ggf. einen Live-Wert im Skript `render`.
- Ohne USB-HID: `tinyusb`, `tinyusb_keyboard`, den `hid:`-Block und das Skript `hid_shortcut` entfernen. Dann im Work-Menü andere Funktionen eintragen.

**Weitere Ideen für dieses Konzept**

1. **Kurz/lang drücken:** Kurz = Aktion, lang (z. B. 0,6 s) = Unteransicht oder Einstellungen. `on_click`/`on_multi_click` des `binary_sensor` nutzen.
2. **Doppelklick als Sicherheitsabfrage** für kritische Aktionen (Garagentor, Alarmanlage), die Taste blinkt bis zur Bestätigung orange.
3. **Profil nach Uhrzeit/Anwesenheit:** Morgens startet die Startseite mit Kalender und Wetter, abends mit Energie und Szenen, im Homeoffice mit Work.
4. **„Bitte nicht stören“-Ampel:** Teams- oder Kalenderstatus (besetzt, im Meeting) als Farbe auf allen LEDs. Außerdem setzt eine Taste den Status.
5. **Meeting-Countdown:** 5 Minuten vor dem nächsten Termin pulsiert „Termine“, eine Minute vorher blinkt die Taste. Ein Druck öffnet den Teams-Link per HID-Shortcut.
6. **Pomodoro mit Statistik:** Fokus-Timer zählt erledigte Runden pro Tag (`globals` mit `restore_value`), Pausen werden grün angezeigt.
7. **Zeiterfassung mit Projekten:** Projekt per Drehgeber wählen, Start/Stopp schreibt in ein HA-`input_select` / `counter` oder per Webhook in Toggl/Clockify.
8. **Quittieren per Knopf:** Ein langer Knopfdruck quittiert alle Benachrichtigungen. Die LED der zuletzt gemeldeten Taste blinkt dann einmal grün.
9. **Bildschirmschoner/Nachtmodus:** Nach X Minuten ohne Tastendruck Displays dimmen (`light.turn_on backlight`), LEDs aus. Nachts nur Meldungen zeigen.
10. **Host-only-Modus:** Ohne Erweiterungsmodul (`on_ext_disconnected`) zeigt H1–H3 direkt die wichtigsten Funktionen, die Navigation wechselt auf den Drehgeber.
11. **Mehrfach-Tippen statt Kategorien:** Eine Taste zeigt einen Task (z. B. „VS Code“) mit seinen Unterfunktionen. Jeder weitere Druck hebt die nächste hervor, nach kurzer Pause wird sie ausgeführt. Das geht mit `on_multi_click` oder einem Zähler plus `delay`.
12. **Listen per Drehgeber:** Termine, ungelesene Mails oder To-dos erscheinen als Liste über mehrere Displays. Der Drehgeber scrollt, ein Knopfdruck öffnet bzw. hakt ab.
13. **PC-Monitor:** CPU, RAM, GPU-Temperatur und laufendes Meeting kommen per HASS.Agent auf eine Taste. Bei hoher Last pulsiert sie orange.
14. **Kamera bei Klingeln:** Ein Snapshot der Türkamera erscheint verkleinert auf einem Display (`online_image`). Ein Druck öffnet die Tür oder schaltet die Gegensprechanlage stumm.
15. **Verbrauchswarnung:** Übersteigt der Netzbezug einen Schwellwert, blinkt „Energie“. Ein Druck zeigt die größten Verbraucher.
16. **Quick-Notes:** Ein Druck legt eine Notiz in einer HA-To-do-Liste an (Text per Drehgeber aus Vorlagen wählen). Nützlich für „Später anrufen“ oder „Einkaufen: Milch“.
17. **Feierabend-Taste:** Zeiterfassung stoppen, PC sperren (mit USB-HID), Licht im Büro aus, Status „abwesend“ – alles mit einem Druck.
18. **Tageszusammenfassung:** Morgens zeigen die Erweiterungstasten nacheinander Wetter, ersten Termin, Pendelzeit und Müllabfuhr; danach geht es auf die normale Startseite.

## Ideen und Anwendungsfälle

### Mit Home Assistant

1. **Szenen-Deck:** Jede Taste zeigt ein Szenen-Icon und eine Status-LED. Der Drehgeber dimmt das zuletzt gewählte Licht.
2. **Raum-Thermostat und Klima:** Pro Taste ein Raum mit Ist- und Soll-Temperatur. Der Drehgeber stellt den Sollwert ein.
3. **Media-Controller:** Cover-Art auf einem Display, daneben Play, Skip und Quelle. Lautstärke per Drehgeber (z. B. Sonos oder Spotify über HA).
4. **Energie-Dashboard:** PV-Leistung, Netzbezug, Akku-Stand, Wallbox und Tagesverbrauch als Mini-Gauges. Ein Tastendruck öffnet ein Detail-Chart.
5. **Videokonferenz- und Streaming-Deck:** Mute, Kamera, Szenenwechsel. Die LED leuchtet rot, solange du „live“ bist.
6. **Status-Wand für Homelab/CI:** Server-Pings, GitHub-Actions-Status, Docker-Container, Ablauf von Zertifikaten. Per Taste einen Rerun über einen HA-Webhook starten.
7. **Sicherheitszentrale:** Alarmanlage scharf/unscharf, Fenster- und Türstatus, Kamera-Snapshot beim Klingeln. Das Garagentor braucht einen Doppeldruck als Bestätigung.
8. **Küchen- und Pomodoro-Timer-Hub:** Mehrere parallele Timer, jeder mit einem Display als Fortschrittsring. Zeit per Drehgeber einstellen, bei Ablauf blinkt die LED.
9. **Familien- und Agenda-Board:** Müllabfuhr, nächste Termine, Wetter, ÖPNV-Abfahrten. Aufgaben per Taste in HA-To-do-Listen abhaken.
10. **Modulares Bedienpult:** Der Host läuft allein mit 4 Funktionen. Steckst du das Erweiterungsmodul an, erscheint automatisch eine erweiterte Seite mit 9 Tasten (`on_ext_connected` + `lvgl.page.show`).

### Als USB-Makro-Tastatur (HID)

1. **Stream-Deck mit F13–F24:** Diese Tasten belegt kein Programm, du ordnest sie frei in OBS, AutoHotkey, PowerToys usw. zu.
2. **Lautstärkeknopf:** Drehgeber = Lauter/Leiser, Taste = Stumm oder Play/Pause.
3. **Kontextabhängiges Pad:** Ein PC-Agent wie HASS.Agent oder IoTLink meldet das aktive Fenster an Home Assistant. Daraufhin wechseln die LVGL-Seite und die Tastenbelegung.
4. **Profile per Drehgeber:** Durch Profile wie VS Code, Teams, OBS oder Photoshop blättern; die Displays zeigen die passenden Icons.
5. **Teams/Zoom-Mute** per Strg+Umschalt+M (Teams) bzw. Alt+A (Zoom), dazu eine rote LED, solange du stummgeschaltet bist (Status über HA).
6. **Fenster-Management:** Auf dem Erweiterungsmodul liegen Win+Pfeil, Strg+Win+Links/Rechts (virtuelle Desktops) und Win+Tab.
7. **Hybrid-Belegung:** Mit PC senden die Tasten HID-Befehle, ohne PC lösen sie Home-Assistant-Aktionen aus (Bedingung `tinyusb.is_mounted`).
8. **Auto-Lock:** Verlässt du laut Home Assistant das Haus, sendet das Gerät Win+L an den PC.
9. **Lock-Status:** Caps-, Num- und Scroll-Lock des PCs als Icon oder LED-Farbe (`binary_sensor` von `tinyusb_keyboard`).
10. **Textbausteine:** Grußformeln, Adresse, Ticket-Vorlagen oder Befehle per `type_text`. Der Text ist templatable und kann z. B. aus einem HA-`text`-Entity kommen.

> ⚠️ Lege keine Passwörter als Textbaustein ab. Sie stünden im Klartext in der Firmware und in der YAML-Datei.

## Grenzen und offene Punkte

**Getestet und offen**

- **Auf echter Hardware getestet:** Host- und Erweiterungsmodul, Displays, Tasten, LEDs und Hot-Plug laufen.
- **Noch ungetestet: USB-HID.** Es ist kompiliert, aber nicht auf Hardware geprüft, auch das deutsche Layout von `type_text` nicht. Ebenso offen: ob serielle Logs neben HID ankommen (siehe [USB-HID](#usb-hid-makro-tastatur)).
- **Je nach Gerät prüfen:** `cs_delay`, `read_delay`, Farbreihenfolge und Offsets der Displays (siehe [Erster Hardware-Test](#erster-hardware-test)).

**Technische Grenzen**

- **Leistung:**
  - Jeder CS-Wechsel kostet `cs_delay` (Standard 10 ms).
  - Ein komplettes Neuzeichnen aller 9 Displays dauert dadurch mindestens etwa 0,1 s plus SPI-Übertragung.
  - Gemessen mit Erweiterungsmodul (10 MHz): `cs_delay: 20ms` ≈ 0,7 s, `cs_delay: 5ms` (Bedienpanel) ≈ 0,35–0,5 s ohne sichtbare Fehler.
  - Sehr flüssige Animationen über mehrere Displays sind nicht realistisch.
- **Display-`rotation`** von ESPHome bzw. LVGL wird nicht unterstützt (sie würde die ganze Fläche drehen). Nutze stattdessen `panel_rotation` und die Anordnung.
- **`lambda:` auf dem Display** funktioniert, ist ohne Framebuffer aber langsam (Zeichnen Pixel für Pixel). Gedacht ist die Komponente für LVGL.

## Credits und Lizenz

- Hardware-Protokoll und Pinbelegung: [Xinyuan-LilyGO/T-Keyboard-S3-Pro](https://github.com/Xinyuan-LilyGO/T-Keyboard-S3-Pro)
- Init-Sequenzen der Displays nach [Arduino_GFX](https://github.com/moononournation/Arduino_GFX) 1.3.7 (`Arduino_ST7735`, `Arduino_GC9107`)
- Lizenz: [MIT](LICENSE)
