# GF110 native diagnostic backend (v0.5.0 development)
This change adds actual register-reading code to the Windows miniport. It is not merely a mock, but no physical execution or safety qualification has occurred. The package still intentionally fails start and is not for installation on a daily-use PC.

The register whitelist contains only read-only observation locations. No IOCTL accepts a user register address. Each access checks reset admission, the existing identified GF110 BAR, PCI memory decoding and D0, freshly translates the exact 4 KiB page, checks containment, maps read-only uncached, reads one DWORD and unmaps. No register writes, interrupts, polling timers or persistent mapping. This does not eliminate surprise-removal or register-side-effect risk; review before binding.

- HPD: DCB-resolved GPIO line, four NV50 register groups, reject output-mode lines; two observations via the existing monitor path. Unknown is not disconnected. No DDC transaction enabled.
- VRAM: FB partition count, disabled mask and enabled partition capacities in MiB, two matching snapshots. No assumption from PCI aperture or 5 GB hardware support. Reject unsupported counts and implausible amounts.
- Temperature: only if fuse access gates and existing temperature setup already match the documented state; otherwise unavailable. Never enable fuse access or change temperature control during diagnostic start.
- Fan: report raw tach count and programmed period only when firmware left the counter enabled; no RPM or fan control without validated reference and fan configuration.
- Ferrox Monitor: optional diagnostic records 10–13 (VRAM, temperature, tach, HPD) in the existing trace stream; these do not advance display gates. Candidate values must be verified against the stock card.

Register provenance: Linux Nouveau GF110 chipset map (nvkm/engine/device/base.c), NV50 GPIO location/sense (nvkm/subdev/gpio/nv50.c), GF100 RAM probe (nvkm/subdev/fb/ramgf100.c), GF100 fuse (nvkm/subdev/fuse/gf100.c), G84 thermal setup/read (nvkm/subdev/therm/g84.c), GT215 fan tach (nvkm/subdev/therm/gt215.c). Reviewed at https://codebrowser.dev/linux/linux/drivers/gpu/drm/nouveau/nvkm/ . Implementation is Ferrox-specific and no source routines copied verbatim.

Next: bounded native I2C with exclusive pad ownership and verified route, real nonempty VidPN mode enumeration and commit, WDDM buffer pinning and validated writable POST path, cold display initialization if POST absent, hardware reset/power/handoff. These remain blockers; do not force successful StartDevice. Actual board evidence is required to establish route and sensor state.
