# Changelog

All notable changes to HomeKnob are listed here. The format follows
[Keep a Changelog](https://keepachangelog.com/en/1.1.0/), and versions follow
[Semantic Versioning](https://semver.org/).

## [Unreleased]

## [0.4.0] – 2026-12-28

### Added
- Laying the palm on the display sends the knob to standby at once. A hand on the display no longer triggers taps or swipes
  (setting "Palm: standby").
- Settings, "Battery": a rough estimate of the remaining time and, on USB, of the time until full. It calibrates itself to the battery.
- Setting "Tap to wake (battery)": when off, the touch chip sleeps too while the display is off. Lifting, turning and the button still wake the knob.
- Start screen: a soft glow behind the dial grows with the progress.

### Changed
- On battery the display now goes completely off soon after the clock appeared ("Hide clock (battery)", 30 seconds by default).
  A tap then shows the clock for 10 seconds, a second tap opens the app. Lifting, turning or the button leads straight to the app.
- New app icon in KnobOS: a house of fine glass lines on a glowing background.
- Faster start: the colored backgrounds are prepared on the second processor core.

### Removed
- "Dark at night (battery)": no longer needed, the display goes off by itself.

### Fixed
- An error on the bus to the radio chip while waking up could restart the knob. It now carries on.
- Waking up on battery: if the display does not start, the knob tries again instead of restarting at once.

## [0.3.0] – 2026-12-25

### Added
- Wi-Fi setup opens by itself when the saved network cannot be found, after about 12 seconds, and says why. Only while the
  knob is in use; "Cancel" keeps it closed until the network was back.
- Clock brightness is set separately for USB and battery, like the clock itself.
- Setting "Dark at night (battery)": no standby clock between the chosen hours (default 11 pm to 6 am).

### Changed
- Much longer battery life: on battery the knob goes to standby after 30 seconds (separate setting for USB, 5 minutes),
  turns the radio off 5 seconds later and lets the processor sleep while the clock stays on.
- Glass design: the state on the tinted card and disc is white instead of the device colour, which was hard to read.
- Automatic power-off on battery is now off by default and counted in hours; set it again if you want it.
- Calmer waking from the standby clock: the clock dims, then the app fades in.
- Right after waking the display responds at once although the Wi-Fi is still starting: values you set show immediately
  and are sent once connected. If that fails, a hint appears and the old value returns.
- The knob reconnects faster after standby, and picked up but not used it goes back to standby after 10 seconds.
- Wi-Fi setup: the list of networks fills while the search runs, and "Search again" can be tapped at any time.
- Updates are looked for once a day while the knob is in use, no longer only after a restart.

### Fixed
- On battery the display no longer stays on for up to 10 minutes when the known adapter does not answer.
- Dimmers that report their level quickly no longer shift the value you are setting: it stays until the dimmer has
  arrived and rests there, and reports coming in while you turn no longer undo the last step.
- The Wi-Fi setup page showed no networks for up to 30 seconds.
- Unplugging USB could turn the display off at once, and the warning "Battery almost empty" was lost in standby.
- With a rotated display the standby clock appeared upside down for a moment when waking up.

## [0.2.1] – 2026-12-22

### Added
- HomeKnob can be installed from the browser with the [web flasher](https://openknobdisplay.github.io/HomeKnob/).

### Changed
- HomeKnob always starts with the overview or favorites instead of the room shown last.
- HomeKnob is also part of [KnobOS](https://github.com/OpenKnobDisplay/KnobOS), together with SoKnob in one firmware.

### Fixed
- Wi-Fi starts more reliably: until its driver is up, the user interface leaves more internal memory free.

## [0.2.0] – 2026-12-22

### Added
- Turning the ring wakes the display, like a tap does. That turn only wakes; before, it moved the selection
  unseen while the display was dark.
- The overview is endless in both directions: after the last symbol or page comes the first one.

### Changed
- Updates now come from the project's new address (organisation OpenKnobDisplay). Version 0.1.0 still finds them.

## [0.1.0] – 2026-12-22

First release. Needs the ioBroker adapter
[ioBroker.homeknob](https://github.com/OpenKnobDisplay/ioBroker.homeknob) 0.0.7 or newer.

### Added
- Repository set up (README, license, changelog).
- Protocol core, WebSocket client and network task; finds the adapter on its own (mDNS).
- User interface: rooms as a device wheel, device view with ring, pairing, glass and classic design, German
  and English; simulator with demo house.
- Firmware of its own for the device (ESP-IDF).
- "No connection" view when the adapter is not reachable for a while (with a short hint first); readable
  hint at the bottom instead of the cut-off one at the top.
- Settings page right of the last room (adapter, pair again and the device settings) in the standalone
  firmware.
- With several adapters in the network the knob prefers the one it is paired with and does not start pairing
  with another one on its own.
- Changing rooms: the next room is already visible next to the current one while swiping, both move in the
  same direction; the settings page works the same way. Small arrows at the edge show where you can swipe.
- Device view: swipe up or down to go to the next or previous device of the room.
- Setting "Favorites": show the favourites as an overview, all devices at a glance as small symbols with their
  state (tap opens, long press switches); in the glass design the symbols are glass discs.
- Start screen with progress: all glass surfaces are prepared while it is shown, so the first transitions no
  longer stutter; Wi-Fi and the adapter search already run meanwhile.
- The display stays bright while the knob searches for the adapter, connects or shows the pairing code (at most
  10 minutes without input).
- Meters: electricity (current power and reading), gas (m³ or kWh) and water (l or m³) with their own icon and
  colour; an energy device no longer needs a solar system.
- Room list: swiping up or down follows the finger and moves by exactly one device.
- Release images, web flasher files, license texts and updates over Wi-Fi (Settings → Update).

### Changed
- Readable texts: names in the room list are never cut (smaller font, else they scroll when selected); texts
  in the device view stay inside the disc and scroll when longer; extra values rotate one at a time;
  short hints on the connection screens, the error detail is under Settings → Adapter.
- The thermostat ring shows the room temperature as a small pointer.
- Blinds and dimmers keep showing the target while they move (travel time from the adapter) and show the
  reported position as a pointer and as "Opening · 27 %"; no more jumping back to intermediate values.
- Settings page with its own background and accent, prepared while idle; its glass card is no longer
  rendered again on every visit, so it opens without delay.
- Device view: the room name sits a little further from the ring.
- The Wi-Fi setup screen opened from the settings can be cancelled again.
- Battery and Wi-Fi signal are reported to the adapter; Settings → Adapter shows the connected instance.
- Smoother colour changes in a room: one ready glass card per device type (prepared while idle), and the
  background only changes colour once the selection rests.
- Room name lower and further from the edge; in the device view the battery icon sits inside the ring.
- The page dots stay correct with more than eight rooms.
- Backgrounds with error diffusion instead of a raster: far fewer visible steps in dark gradients.

[Unreleased]: https://github.com/OpenKnobDisplay/HomeKnob/compare/v0.4.0...HEAD
[0.4.0]: https://github.com/OpenKnobDisplay/HomeKnob/compare/v0.3.0...v0.4.0
[0.3.0]: https://github.com/OpenKnobDisplay/HomeKnob/compare/v0.2.1...v0.3.0
[0.2.1]: https://github.com/OpenKnobDisplay/HomeKnob/compare/v0.2.0...v0.2.1
[0.2.0]: https://github.com/OpenKnobDisplay/HomeKnob/compare/v0.1.0...v0.2.0
[0.1.0]: https://github.com/OpenKnobDisplay/HomeKnob/releases/tag/v0.1.0
