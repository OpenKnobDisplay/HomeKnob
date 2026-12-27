# HomeKnob

Freie Smarthome-Steuerung für den **Waveshare ESP32-P4-Knob-Touch-AMOLED-1.75**: rundes 466×466-AMOLED,
Drehring, Touch, Akku. Licht dimmen, Rollläden, Heizung, Szenen, Energie und Meldungen – bedient mit dem
Drehring. Angebunden über den ioBroker-Adapter [ioBroker.homeknob](https://github.com/OpenKnobDisplay/ioBroker.homeknob).

| | | |
|:-:|:-:|:-:|
| <img src="docs/img/de/uebersicht-favoriten.webp" width="220" alt="Übersicht"> | <img src="docs/img/de/licht.webp" width="220" alt="Licht"> | <img src="docs/img/de/heizung.webp" width="220" alt="Heizung"> |
| Übersicht | Licht | Heizung |

Bilder aus dem Simulator. **Anleitung:** [Deutsch und Englisch](docs/README.md) · **Guide in English:** [docs](docs/README.md)

> **Status: frühe Version.** Noch jung: Fehler und Wünsche bitte als Issue melden.

## Installieren

1. Adapter [ioBroker.homeknob](https://github.com/OpenKnobDisplay/ioBroker.homeknob) ab 0.0.7 in ioBroker installieren.
2. Firmware im Browser aufspielen (Chrome oder Edge am Computer, Gerät per USB-C):
   **[Web-Flasher](https://openknobdisplay.github.io/HomeKnob/)**. Ohne Browser: `homeknob-<Version>-full.bin` vom neuesten
   [Release](../../releases) mit `esptool --chip esp32p4 write-flash 0 homeknob-<Version>-full.bin` (löscht WLAN und
   Einstellungen).
3. Das Gerät öffnet einen eigenen Hotspot; über den QR-Code am Display mit dem Handy das WLAN einrichten (nur
   2,4 GHz). Danach findet es den Adapter und zeigt einen Code zum Koppeln.

Spätere Versionen kommen über WLAN (Einstellungen → Update). Benutzung auf eigene Gefahr, ohne Gewährleistung
(siehe [LICENSE](LICENSE), Abschnitte 7 und 8); das Aufspielen fremder Firmware kann die Gewährleistung des
Herstellers berühren.

## So funktioniert es

- Der Adapter kündigt sich im Heimnetz an (mDNS `_homeknob._tcp`), der Knob findet ihn selbst. Ein neuer Knob
  zeigt einen sechsstelligen Code; im Adapter eingeben (Reiter „Knobs“), dann ist er gekoppelt.
- Gibt es mehrere Adapter im Netz (z. B. ein Testsystem), bevorzugt der Knob den, mit dem er gekoppelt ist,
  und koppelt sich nicht von selbst mit einem anderen.
- Räume, Geräte und Favoriten kommen aus dem Adapter, alle Knobs zeigen dasselbe. Nach links und rechts
  wischen wechselt den Raum, Drehen wählt ein Gerät, Tippen öffnet es.
- Ist der Adapter nicht erreichbar, zeigt der Knob nach kurzer Zeit „Keine Verbindung“ und versucht es weiter.
- Rechts neben dem letzten Raum liegen die Einstellungen (Adapter, Neu koppeln, Helligkeit, WLAN, Update …).
  In KnobOS stehen sie in der App „Einstellungen“.
- Protokoll: [doc/protocol.md im Adapter](https://github.com/OpenKnobDisplay/ioBroker.homeknob/blob/main/doc/protocol.md).

HomeKnob ist eine App auf [KnobCore](https://github.com/OpenKnobDisplay/KnobCore) und läuft auf zwei Arten:

- **allein** als eigene Firmware (wie [SoKnob](https://github.com/OpenKnobDisplay/SoKnob) für Sonos),
- **zusammen mit anderen Apps** in [KnobOS](https://github.com/OpenKnobDisplay/KnobOS), umgeschaltet mit der
  Gehäusetaste wie bei einer Smartwatch.

## Bausteine

| Projekt | Rolle |
|---|---|
| [KnobCore](https://github.com/OpenKnobDisplay/KnobCore) | Gemeinsamer Kern: Board, Display, Touch, Ring, Akku, WLAN, OTA, Rahmen der Oberfläche |
| HomeKnob (dieses Repo) | Smarthome-App: Räume, Geräte, Szenen |
| [ioBroker.homeknob](https://github.com/OpenKnobDisplay/ioBroker.homeknob) | ioBroker-Adapter: Server für die Knobs, Zuordnung der Datenpunkte |
| [SoKnob](https://github.com/OpenKnobDisplay/SoKnob) | Sonos-App, läuft auch allein |
| [KnobOS](https://github.com/OpenKnobDisplay/KnobOS) | Firmware mit mehreren Apps und App-Auswahl |

## Simulator und Tests

```bash
cmake -S firmware/sim -B firmware/sim/build -G Ninja && cmake --build firmware/sim/build
firmware/sim/build/homeknob_sim --hk-demo                 # erfundenes Haus, ohne Server; Doku-Bilder: firmware/tools/doc_shots.sh
firmware/sim/build/homeknob_sim --server HOST:8099        # echter Adapter, nur lesend (--hk-write sendet Befehle)
cmake -S firmware/test -B firmware/test/build -G Ninja && cmake --build firmware/test/build \
  && ctest --test-dir firmware/test/build --output-on-failure
```

Abhängigkeiten kommen beim Bauen über den Komponenten-Manager von ESP-IDF direkt von GitHub (keine lokalen
Kopien).

## Lizenz

Apache License 2.0, siehe [LICENSE](LICENSE). Software und Schriften Dritter stehen in
[firmware/THIRD_PARTY.md](firmware/THIRD_PARTY.md). Unabhängiges Hobbyprojekt, nicht von Waveshare.
