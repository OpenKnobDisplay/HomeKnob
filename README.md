# HomeKnob

Freie Smarthome-Steuerung für den **Waveshare ESP32-P4-Knob-Touch-AMOLED-1.75**: rundes 466×466-AMOLED,
Drehring, Touch, Akku. Licht dimmen, Rollläden, Heizung, Szenen, Energie und Meldungen – bedient mit dem
Drehring. Angebunden per MQTT (z. B. ioBroker, Home Assistant).

> **Status: Konzept.** Noch kein lauffähiger Code.

HomeKnob ist eine App auf [KnobCore](https://github.com/timo-g/KnobCore) und läuft auf zwei Arten:

- **allein** als eigene Firmware (wie [SoKnob](https://github.com/timo-g/SoKnob) für Sonos),
- **zusammen mit anderen Apps** in [KnobOS](https://github.com/timo-g/KnobOS), umgeschaltet mit der
  Gehäusetaste wie bei einer Smartwatch (geplant).

## Bausteine

| Projekt | Rolle |
|---|---|
| [KnobCore](https://github.com/timo-g/KnobCore) | Gemeinsamer Kern: Board, Display, Touch, Ring, Akku, WLAN, OTA, Rahmen der Oberfläche |
| HomeKnob (dieses Repo) | Smarthome-App: Geräte, Szenen, Anbindung per MQTT |
| [SoKnob](https://github.com/timo-g/SoKnob) | Sonos-App, läuft auch allein |
| [KnobOS](https://github.com/timo-g/KnobOS) | Firmware mit mehreren Apps und App-Auswahl (geplant) |

Abhängigkeiten kommen beim Bauen über den Komponenten-Manager von ESP-IDF direkt von GitHub (keine lokalen
Kopien).

## Lizenz

Apache License 2.0, siehe [LICENSE](LICENSE). Unabhängiges Hobbyprojekt, nicht von Waveshare.
