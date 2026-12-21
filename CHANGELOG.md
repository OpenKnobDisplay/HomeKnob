# Changelog

All notable changes to HomeKnob are listed here. The format follows
[Keep a Changelog](https://keepachangelog.com/en/1.1.0/), and versions follow
[Semantic Versioning](https://semver.org/).

## [Unreleased]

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
