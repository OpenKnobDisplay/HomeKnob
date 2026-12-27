# Installation

[Overview](../README.md) · **Installation** · [Usage](usage.md)

## What you need

- **Waveshare ESP32-P4-Knob-Touch-AMOLED-1.75** (with or without battery).
- A **USB-C data cable** and a computer with **Chrome or Edge**.
- A **2.4 GHz Wi-Fi**; the device's radio does not support 5 GHz.
- A phone for the Wi-Fi setup.
- **ioBroker** with the adapter [ioBroker.homeknob](https://github.com/OpenKnobDisplay/ioBroker.homeknob) 0.0.7 or
  later on the same network.

## 1. Flash the firmware

1. Open the **[web flasher](https://openknobdisplay.github.io/HomeKnob/)** in Chrome or Edge.
2. Connect the device via USB (no USB hub), choose **Install**, then the serial port.
3. On the first installation confirm "Erase device". Installing takes about 5 minutes.

If the computer does not detect the device: **hold BOOT, plug in, release**, then try again.

Without a browser, flash `homeknob-<version>-full.bin` from the latest
[release](https://github.com/OpenKnobDisplay/HomeKnob/releases) with `esptool` (erases Wi-Fi and settings):

```bash
esptool --chip esp32p4 write-flash 0 homeknob-<version>-full.bin
```

## 2. Set up Wi-Fi

1. The display shows a **QR code**: the device has opened its own hotspot.
2. Scan the QR code with the phone camera and join. If the setup page does not open by itself, the display shows
   a second QR code with the address.
3. Choose your home network, enter the password, tap **Connect**.

If the device later cannot find its Wi-Fi, the setup opens by itself after about 12 seconds. By hand:
Settings → Wi-Fi.

## 3. Pair with the adapter

1. Add rooms and devices in the adapter, see the
   [adapter settings](https://github.com/OpenKnobDisplay/ioBroker.homeknob/blob/main/doc/settings.md).
2. The knob finds the adapter by itself (mDNS) and shows a **six-digit code**.
3. Open the tab **Knobs** in the adapter settings, type in the code and press **Connect** (adapter before 0.0.13: tab "Test").

The knob then shows your rooms. Pair more knobs the same way; all of them show the same devices.

## Updates

Settings → tap **Update** to look for a new version, tap again to install it. On battery this needs at least 30 %
charge. Over USB: as for the installation, but without "Erase device"; Wi-Fi and settings are kept.

## Reset

Settings → **Factory reset** → tap twice erases Wi-Fi, settings and sign-ins.

## Troubleshooting

| Problem | Solution |
|---|---|
| Network missing from the list | It only transmits on 5 GHz or is too far away. |
| "Looking for adapter …" does not end | Is the instance running? Knob and ioBroker must be on the same network; guest Wi-Fi and "client isolation" block discovery. In Docker the container needs the network mode "host". |
| "Own adapter missing" | The knob only sees another adapter than the one it is paired with. To switch, tap **Pair again**. |
| "No connection" | Settings → Adapter shows the address and the reason. The knob keeps trying. |
| Device does not respond | Hold the case button → "Restart". Holding very long (6 s) switches it off hard. |
