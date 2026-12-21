# HomeKnob

Freie Smarthome-Steuerung für den **Waveshare ESP32-P4-Knob-Touch-AMOLED-1.75**: rundes 466×466-AMOLED,
Drehring, Touch, Akku. Licht dimmen, Rollläden, Heizung, Szenen, Energie und Meldungen – bedient mit dem
Drehring. Angebunden über den ioBroker-Adapter [ioBroker.homeknob](https://github.com/timo-g/ioBroker.homeknob).

> **Status: in Entwicklung.** Verbinden, Koppeln, Räume und Geräte bedienen laufen auf dem Gerät und im
> Simulator; noch kein Release.

## So funktioniert es

- Der Adapter kündigt sich im Heimnetz an (mDNS `_homeknob._tcp`), der Knob findet ihn selbst. Ein neuer Knob
  zeigt einen sechsstelligen Code; im Adapter eingeben (Reiter „Test“), dann ist er gekoppelt.
- Gibt es mehrere Adapter im Netz (z. B. ein Testsystem), bevorzugt der Knob den, mit dem er gekoppelt ist,
  und koppelt sich nicht von selbst mit einem anderen.
- Räume, Geräte und Favoriten kommen aus dem Adapter, alle Knobs zeigen dasselbe. Nach links und rechts
  wischen wechselt den Raum, Drehen wählt ein Gerät, Tippen öffnet es.
- Ist der Adapter nicht erreichbar, zeigt der Knob nach kurzer Zeit „Keine Verbindung“ und versucht es weiter.
- Rechts neben dem letzten Raum liegen die Einstellungen (Adapter, Neu koppeln, Helligkeit, WLAN, Update …).
  In KnobOS stehen sie in der App „Einstellungen“.
- Protokoll: [doc/protocol.md im Adapter](https://github.com/timo-g/ioBroker.homeknob/blob/main/doc/protocol.md).

HomeKnob ist eine App auf [KnobCore](https://github.com/timo-g/KnobCore) und läuft auf zwei Arten:

- **allein** als eigene Firmware (wie [SoKnob](https://github.com/timo-g/SoKnob) für Sonos),
- **zusammen mit anderen Apps** in [KnobOS](https://github.com/timo-g/KnobOS), umgeschaltet mit der
  Gehäusetaste wie bei einer Smartwatch (geplant).

## Bausteine

| Projekt | Rolle |
|---|---|
| [KnobCore](https://github.com/timo-g/KnobCore) | Gemeinsamer Kern: Board, Display, Touch, Ring, Akku, WLAN, OTA, Rahmen der Oberfläche |
| HomeKnob (dieses Repo) | Smarthome-App: Räume, Geräte, Szenen |
| [ioBroker.homeknob](https://github.com/timo-g/ioBroker.homeknob) | ioBroker-Adapter: Server für die Knobs, Zuordnung der Datenpunkte |
| [SoKnob](https://github.com/timo-g/SoKnob) | Sonos-App, läuft auch allein |
| [KnobOS](https://github.com/timo-g/KnobOS) | Firmware mit mehreren Apps und App-Auswahl (geplant) |

## Simulator und Tests

```bash
cmake -S firmware/sim -B firmware/sim/build -G Ninja && cmake --build firmware/sim/build
firmware/sim/build/homeknob_sim --hk-demo                 # erfundenes Haus, ohne Server
firmware/sim/build/homeknob_sim --server HOST:8099        # echter Adapter, nur lesend (--hk-write sendet Befehle)
cmake -S firmware/test -B firmware/test/build -G Ninja && cmake --build firmware/test/build \
  && ctest --test-dir firmware/test/build --output-on-failure
```

Abhängigkeiten kommen beim Bauen über den Komponenten-Manager von ESP-IDF direkt von GitHub (keine lokalen
Kopien).

## Lizenz

Apache License 2.0, siehe [LICENSE](LICENSE). Unabhängiges Hobbyprojekt, nicht von Waveshare.
