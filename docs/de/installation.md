# Installation

[Übersicht](../README.md) · **Installation** · [Bedienung](bedienung.md)

## Was du brauchst

- **Waveshare ESP32-P4-Knob-Touch-AMOLED-1.75** (mit oder ohne Akku).
- Ein **USB-C-Datenkabel** und einen Computer mit **Chrome oder Edge**.
- Ein **2,4-GHz-WLAN**; 5 GHz kann der Funkchip des Geräts nicht.
- Ein Handy für die WLAN-Einrichtung.
- **ioBroker** mit dem Adapter [ioBroker.homeknob](https://github.com/OpenKnobDisplay/ioBroker.homeknob) ab 0.0.7
  im selben Netz.

## 1. Firmware aufspielen

1. Den **[Web-Flasher](https://openknobdisplay.github.io/HomeKnob/)** in Chrome oder Edge öffnen (die Seite ist englisch).
2. Gerät per USB anschließen (kein USB-Hub), **Install** wählen, dann den seriellen Anschluss.
3. Bei der ersten Installation „Erase device“ (Gerät löschen) bestätigen. Das Aufspielen dauert etwa 5 Minuten.

Erkennt der Computer das Gerät nicht: **BOOT-Taste halten, einstecken, loslassen**, dann erneut versuchen.

Ohne Browser: `homeknob-<Version>-full.bin` vom neuesten [Release](https://github.com/OpenKnobDisplay/HomeKnob/releases) mit
`esptool` aufspielen (löscht WLAN und Einstellungen):

```bash
esptool --chip esp32p4 write-flash 0 homeknob-<Version>-full.bin
```

## 2. WLAN einrichten

1. Das Display zeigt einen **QR-Code**: Das Gerät hat einen eigenen Hotspot geöffnet.
2. QR-Code mit der Handykamera scannen und verbinden. Öffnet sich die Einrichtungsseite nicht von selbst, zeigt
   das Display einen zweiten QR-Code mit der Adresse.
3. Heimnetz wählen, Passwort eingeben, **Verbinden**.

Findet das Gerät sein WLAN später nicht mehr, öffnet sich die Einrichtung nach etwa 12 Sekunden von selbst.
Von Hand: Einstellungen → WLAN.

## 3. Mit dem Adapter koppeln

1. Im Adapter Räume und Geräte anlegen, siehe
   [Einstellungen des Adapters](https://github.com/OpenKnobDisplay/ioBroker.homeknob/blob/main/doc/de/settings.md).
2. Der Knob findet den Adapter selbst (mDNS) und zeigt einen **sechsstelligen Code**.
3. In den Einstellungen des Adapters den Reiter **Knobs** öffnen, den Code eintippen und **Verbinden** drücken (Adapter vor 0.0.13: Reiter „Test“).

Danach zeigt der Knob deine Räume. Weitere Knobs koppelst du genauso; alle zeigen dieselben Geräte.

## Updates

Einstellungen → **Update** antippen sucht nach einer neuen Version, erneutes Antippen installiert sie. Am Akku
geht das erst ab 30 % Ladung. Über USB: wie bei der Installation, aber ohne „Gerät löschen“; WLAN und
Einstellungen bleiben.

## Zurücksetzen

Einstellungen → **Werkseinstellungen** → zweimal tippen löscht WLAN, Einstellungen und Anmeldungen.

## Probleme

| Problem | Lösung |
|---|---|
| Netz fehlt in der Liste | Es sendet nur im 5-GHz-Band oder ist zu weit weg. |
| „Suche Adapter …“, „Kein Adapter gefunden“ | Läuft die Instanz? Knob und ioBroker müssen im selben Netz sein; Gast-WLAN und „Client-Isolation“ verhindern die Suche. In Docker braucht der Container den Netzwerkmodus „host“. |
| „Eigener Adapter fehlt“ | Der Knob sieht nur einen anderen Adapter als den, mit dem er gekoppelt ist. Soll er wechseln: **Neu koppeln** antippen. |
| „Adapter antwortet nicht“ | Einstellungen → Adapter zeigt Adresse und Grund. Der Knob versucht es weiter. |
| Gerät reagiert nicht | Gehäusetaste halten → „Neu starten“. Sehr lang halten (6 s) schaltet hart aus. |
