# CHL8266 direct I2C — read-only research interface

Status: research interface only. No transport is implemented in Ferrox, no
bus transaction has been performed by this code, and no register map is
asserted here. This document records the interface contract a future
transport would have to satisfy, so the safety rules are testable before
any hardware path exists.

## Context

The CHL8266 is the voltage controller on the GTX 570 board, observed at
7-bit I2C address `0x46` through existing monitoring research (HWiNFO
shared memory as a bridge; NVAPI on driver 391.35 cannot reach the internal
bus). The long-term goal is a direct Ferrox kernel route through the GF110
I2C controller over MMIO, read-only, with no HWiNFO reliance. That route
does not exist yet and is not part of v0.6.0.

## Contract (`ferrox::v060::chl8266` in `include/gtx570/v060_offline.h`)

1. **Read-only, structurally.** The only operation type is checked by
   `check_access`: any `Op::Write` is denied with `chl8266.write_denied`,
   even for an allowlisted register. There is no write API to call.
2. **Allowlist or deny.** A register may be read only if the caller passes
   it in an explicit allowlist built from verified register research. The
   default posture is an empty allowlist, which denies every register
   (`chl8266.register_not_allowlisted`). No register is pre-approved by
   this document; adding one requires cited evidence (datasheet, captured
   trace, or cross-checked tool output) recorded with the change.
3. **Raw values are primary.** Captured words are decoded with PMBus
   LINEAR11 (`decode_linear11`: signed 5-bit exponent, signed 11-bit
   mantissa) and preserved unscaled. `scale_reading` only produces a
   scaled view when the caller supplies an explicit positive factor.
   The CHL8266 current/power scaling question (x5 vs x10) is unresolved;
   Seth's standing rule is x10, pending calibration against a known load.
   No factor is baked into code, and reports must show raw and scaled
   side by side with the factor named.
4. **Temperature conversion is open.** The displayed ~27 C VRM temperature
   is a bad conversion by the monitoring tools, not a stuck sensor. The
   correct NTC conversion needs raw capture under load and is not guessed
   here.
5. **No silent fallback.** If a future transport cannot reach address
   `0x46`, it must report that plainly. It must not substitute HWiNFO
   values and present them as direct reads.

## Qualification gates before any real transaction

- Register allowlist entries each backed by cited research.
- Transport reviewed as read-only at the bus level (no write cycles
  reachable), with bus arbitration/timeout behaviour documented.
- Explicit per-run approval for a physical run, one test at a time, with
  raw capture preserved for the scaling and temperature questions above.
- Comparison against the HWiNFO bridge readings from the same load state
  before any value is treated as reliable.

Until those gates pass, CHL8266 support in Ferrox is exactly what is in
this branch: types, decoders, and deny-by-default checks, tested offline
with synthetic values.
