# Changelog

## v0.6.0-dev — offline diagnostics (Project Genesis 2027, branch `genesis-2027`)

Offline only: no VBIOS flash, no driver install, no hardware operations.
Baseline v0.5.9-dev (`4b9edbe`, `8d8347d`).

- Added `include/gtx570/v060_offline.h`: pure host-side diagnostics with
  stable codes — PCI BAR/BAR-set and identity validation, EDID base-block
  parsing, DDC EDID read planning (E-DDC segments), HPD debounce,
  install/rollback safety gate decisions (VBIOS flash always denied,
  reboot never automatic), and a CHL8266 read-only research interface
  (deny-by-default register allowlist, LINEAR11 decode, explicit scaling).
- Added `tests/v060_offline.cpp`: standalone, hardware-free test suite
  (72 checks, passing in a Linux VM).
- Added `docs/V060.md` and `docs/CHL8266-I2C-READONLY.md`.

Not included: CMake wiring for the new suite, any bus transport, any
physical hardware qualification, operational startup.

## v0.5.9-dev

GF110 startup diagnostics: read-only clock decoding, per-partition VRAM
validation, identification checkpoints. See `docs/V059.md`. Operational
startup remains blocked; Panel release is v0.5.8-RC.2.
