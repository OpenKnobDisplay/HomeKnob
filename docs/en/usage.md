# Usage

[Overview](../README.md) · [Installation](installation.md) · **Usage**

The device UI is available in German and English (Settings → Language). Labels below use the English UI.

## Rooms and devices

| | | |
|:-:|:-:|:-:|
| <img src="../img/en/favoriten.webp" width="220" alt="Favorites as a list"> | <img src="../img/en/uebersicht-favoriten.webp" width="220" alt="Favorites as an overview"> | <img src="../img/en/raum.webp" width="220" alt="Room"> |
| Favorites as a list | Favorites as an overview | Room |

The first page shows the favorites, followed by the rooms and, at the far right, the settings. In
[KnobOS](https://github.com/OpenKnobDisplay/KnobOS) the settings are in the app of that name.

| Gesture | In the list | In a device |
|---|---|---|
| **Rotary ring** | choose a device | set the value |
| **Tap** | open the chosen device, run a scene | switch, see below |
| **Long press** (0.5 s) | switch a light or socket at once, run a scene | – |
| **Swipe left/right** | next/previous room | right: back to the list |
| **Swipe up/down** | scroll the list | next/previous device of the room |

In the overview, a tap opens the symbol under your finger. Devices that are on glow in their colour.

A short press on the **case button** goes to standby and back, holding it opens the menu to power off or restart.
In standby the first touch or turn only wakes the device, it changes nothing.

## Devices

| | | |
|:-:|:-:|:-:|
| <img src="../img/en/licht.webp" width="220" alt="Light"> | <img src="../img/en/rollladen.webp" width="220" alt="Blind, moving"> | <img src="../img/en/heizung.webp" width="220" alt="Heating"> |
| Light | Blind, moving | Heating |

| Device | Turn | Tap the centre |
|---|---|---|
| Light | brightness, if dimmable | on/off |
| Switch | – | on/off |
| Blind | position (0 = closed, 100 = open) | stop while it moves; otherwise fully open or closed |
| Heating | target temperature | – |
| Scene | – | run (already in the list) |
| Sensor, energy, meters | – | – (display only) |

The dot on the ring is the value you set. The small mark shows the measured one: the room temperature for heating,
the current position while a blind is moving.

Energy and sensors show the main value large; further values take turns in the line below.

| | |
|:-:|:-:|
| <img src="../img/en/energie.webp" width="220" alt="Energy"> | <img src="../img/en/einstellungen.webp" width="220" alt="Settings"> |
| Energy | Settings |

## Settings

Tap a value, then turn; tap again to finish. HomeKnob adds three entries of its own:

| Setting | Meaning |
|---|---|
| Adapter | state of the connection, below it the instance or address, or the reason of a problem |
| Pair again | forgets the pairing and shows a new code |
| Favorites | list or overview (symbols) |

All other entries (display, standby, battery, design, Wi-Fi, update …) come from the shared core and are described in the
[SoKnob guide](https://github.com/OpenKnobDisplay/SoKnob/blob/main/docs/en/usage.md#settings).

Classic design instead of Glass:

| | |
|:-:|:-:|
| <img src="../img/en/klassisch-favoriten.webp" width="165" alt="Favorites"> | <img src="../img/en/klassisch-licht.webp" width="165" alt="Light"> |
| Favorites | Light |

All pictures were taken with the simulator and show an invented house.
