# Bedienung

[Übersicht](../README.md) · [Installation](installation.md) · **Bedienung**

## Raum und Gerät

| | | |
|:-:|:-:|:-:|
| <img src="../img/de/favoriten.webp" width="220" alt="Favoriten als Liste"> | <img src="../img/de/uebersicht-favoriten.webp" width="220" alt="Favoriten als Übersicht"> | <img src="../img/de/raum.webp" width="220" alt="Raum"> |
| Favoriten als Liste | Favoriten als Übersicht | Raum |

Die erste Seite zeigt die Favoriten, danach folgen die Räume und ganz rechts die Einstellungen. In
[KnobOS](https://github.com/OpenKnobDisplay/KnobOS) stehen die Einstellungen in der gleichnamigen App.

| Geste | In der Liste | In einem Gerät |
|---|---|---|
| **Drehring** | Gerät wählen | Wert stellen |
| **Tippen** | gewähltes Gerät öffnen, Szene auslösen | schalten, siehe unten |
| **Lang drücken** (0,5 s) | Licht oder Schalter sofort umschalten, Szene auslösen | – |
| **Wischen links/rechts** | nächster/voriger Raum | nach rechts: zurück zur Liste |
| **Wischen hoch/runter** | Liste blättern | nächstes/voriges Gerät des Raums |

In der Übersicht öffnet Tippen das Symbol unter dem Finger. Eingeschaltete Geräte leuchten in ihrer Farbe.

Die **Gehäusetaste** schaltet kurz gedrückt in den Standby und zurück, gehalten öffnet sie das Menü
Ausschalten/Neu starten. Im Standby weckt die erste Berührung oder Drehung nur, sie verstellt nichts.

## Geräte

| | | |
|:-:|:-:|:-:|
| <img src="../img/de/licht.webp" width="220" alt="Licht"> | <img src="../img/de/rollladen.webp" width="220" alt="Rollladen, fährt gerade"> | <img src="../img/de/heizung.webp" width="220" alt="Heizung"> |
| Licht | Rollladen, fährt gerade | Heizung |

| Gerät | Drehen | Tippen auf die Mitte |
|---|---|---|
| Licht | Helligkeit, wenn dimmbar | an/aus |
| Schalter | – | an/aus |
| Rollladen | Position (0 = zu, 100 = offen) | anhalten, solange er fährt; sonst ganz auf oder zu |
| Heizung | Solltemperatur | – |
| Szene | – | auslösen (schon in der Liste) |
| Sensor, Energie, Zähler | – | – (nur Anzeige) |

Der Punkt am Ring ist der eingestellte Wert. Der kleine Strich zeigt den gemessenen: die Raumtemperatur bei der
Heizung, den aktuellen Stand, solange ein Rollladen fährt.

Energie und Sensoren zeigen den wichtigsten Wert groß, weitere Werte wechseln sich in der Zeile darunter ab.

| | |
|:-:|:-:|
| <img src="../img/de/energie.webp" width="220" alt="Energie"> | <img src="../img/de/einstellungen.webp" width="220" alt="Einstellungen"> |
| Energie | Einstellungen |

## Einstellungen

Wert antippen, dann drehen; erneut tippen beendet. HomeKnob bringt drei eigene Einträge mit:

| Einstellung | Bedeutung |
|---|---|
| Adapter | Zustand der Verbindung, darunter Instanz bzw. Adresse oder Grund der Störung |
| Neu koppeln | vergisst die Kopplung und zeigt einen neuen Code |
| Favoriten | Liste oder Übersicht (Symbole) |

Die übrigen Einträge (Display, Standby, Akku, Design, WLAN, Update …) kommen aus dem gemeinsamen Kern und sind bei
[SoKnob](https://github.com/OpenKnobDisplay/SoKnob/blob/main/docs/de/bedienung.md#einstellungen) beschrieben.

Design Klassisch statt Glas:

| | |
|:-:|:-:|
| <img src="../img/de/klassisch-favoriten.webp" width="165" alt="Favoriten"> | <img src="../img/de/klassisch-licht.webp" width="165" alt="Licht"> |
| Favoriten | Licht |

Alle Bilder stammen aus dem Simulator und zeigen ein erfundenes Haus.
