// Ferrox v0.6.0 offline diagnostics (Project Genesis 2027, Worker 06).
//
// Pure, header-only, host-side validation. This header performs NO hardware
// access: no PCI config writes, no MMIO, no I2C/DDC bus transactions, no
// driver install, no VBIOS access. Every function operates only on values
// the caller already captured, so it is safe to run in a VM or CI and its
// results are diagnostics, never proof of physical hardware behaviour.
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace ferrox::v060 {

enum class Severity { Info, Warning, Error };

struct Diagnostic {
  Severity severity;
  const char* code;    // stable machine-readable code
  std::string message; // human-readable detail
};

inline bool has_error(const std::vector<Diagnostic>& diags) {
  for (const auto& d : diags)
    if (d.severity == Severity::Error) return true;
  return false;
}

// ---------------------------------------------------------------- PCI ----
struct PciBar {
  std::uint64_t base = 0;
  std::uint64_t size = 0;
  bool is_io = false;
  bool is_64bit = false;
  bool is_prefetchable = false;
  bool assigned = false; // firmware/OS assigned a nonzero base
};

struct PciIdentity {
  std::uint16_t vendor_id = 0;
  std::uint16_t device_id = 0;
  std::uint16_t subsystem_vendor_id = 0;
  std::uint16_t subsystem_id = 0;
  std::uint8_t revision_id = 0;
  std::uint8_t class_code = 0;    // 0x03 = display controller
  std::uint8_t subclass = 0;
};

inline bool is_power_of_two(std::uint64_t v) { return v != 0 && (v & (v - 1)) == 0; }

// Validate one BAR as captured from PCI configuration space.
// Unassigned BARs (size 0) are reported, not treated as errors, because a
// diagnostic capture may legitimately include them.
inline std::vector<Diagnostic> validate_bar(std::size_t index, const PciBar& bar) {
  std::vector<Diagnostic> out;
  const std::string tag = "BAR" + std::to_string(index) + ": ";
  if (bar.size == 0) {
    out.push_back({Severity::Info, "pci.bar.unimplemented", tag + "size 0 (unimplemented)"});
    if (bar.assigned)
      out.push_back({Severity::Error, "pci.bar.assigned_without_size",
                     tag + "marked assigned but size is 0"});
    return out;
  }
  if (!is_power_of_two(bar.size))
    out.push_back({Severity::Error, "pci.bar.size_not_power_of_two",
                   tag + "size is not a power of two"});
  if (bar.is_io && bar.size > 256)
    out.push_back({Severity::Warning, "pci.bar.io_oversized",
                   tag + "I/O BAR larger than 256 bytes is unusual"});
  if (bar.is_io && bar.is_64bit)
    out.push_back({Severity::Error, "pci.bar.io_64bit", tag + "I/O BAR cannot be 64-bit"});
  if (bar.is_io && bar.is_prefetchable)
    out.push_back({Severity::Error, "pci.bar.io_prefetchable",
                   tag + "I/O BAR cannot be prefetchable"});
  if (!bar.assigned) {
    out.push_back({Severity::Warning, "pci.bar.unassigned",
                   tag + "has size but no assigned base"});
    return out;
  }
  if (bar.base == 0)
    out.push_back({Severity::Error, "pci.bar.base_zero", tag + "assigned with base 0"});
  if (is_power_of_two(bar.size) && (bar.base & (bar.size - 1)) != 0)
    out.push_back({Severity::Error, "pci.bar.base_misaligned",
                   tag + "base is not aligned to BAR size"});
  if (!bar.is_64bit && !bar.is_io && bar.base > 0xFFFFFFFFull)
    out.push_back({Severity::Error, "pci.bar.base_above_4g_32bit",
                   tag + "32-bit memory BAR base above 4 GiB"});
  if (bar.base + bar.size < bar.base)
    out.push_back({Severity::Error, "pci.bar.range_overflow", tag + "base+size overflows"});
  return out;
}

// Validate a full BAR set (up to 6 slots): per-BAR checks, 64-bit BAR slot
// consumption, and pairwise overlap of assigned ranges of the same type.
inline std::vector<Diagnostic> validate_bar_set(const std::vector<PciBar>& bars) {
  std::vector<Diagnostic> out;
  if (bars.size() > 6)
    out.push_back({Severity::Error, "pci.bar.too_many", "more than 6 BAR slots"});
  for (std::size_t i = 0; i < bars.size(); ++i) {
    auto d = validate_bar(i, bars[i]);
    out.insert(out.end(), d.begin(), d.end());
    if (bars[i].is_64bit && !bars[i].is_io && bars[i].size != 0) {
      if (i + 1 >= bars.size()) {
        out.push_back({Severity::Error, "pci.bar.64bit_no_upper_slot",
                       "64-bit BAR in last slot has no upper half"});
      } else if (bars[i + 1].size != 0 || bars[i + 1].assigned) {
        out.push_back({Severity::Error, "pci.bar.64bit_upper_slot_in_use",
                       "slot after 64-bit BAR must be the consumed upper half"});
      }
    }
  }
  for (std::size_t i = 0; i < bars.size(); ++i) {
    if (!bars[i].assigned || bars[i].size == 0) continue;
    for (std::size_t j = i + 1; j < bars.size(); ++j) {
      if (!bars[j].assigned || bars[j].size == 0) continue;
      if (bars[i].is_io != bars[j].is_io) continue; // separate address spaces
      const std::uint64_t a0 = bars[i].base, a1 = bars[i].base + bars[i].size;
      const std::uint64_t b0 = bars[j].base, b1 = bars[j].base + bars[j].size;
      if (a0 < b1 && b0 < a1)
        out.push_back({Severity::Error, "pci.bar.overlap",
                       "BAR" + std::to_string(i) + " overlaps BAR" + std::to_string(j)});
    }
  }
  return out;
}

// Identity check against caller-supplied expectations. Expected IDs are
// parameters, not hard-coded claims: the caller states which board it
// captured and this reports mismatch instead of assuming a device table.
inline std::vector<Diagnostic> validate_identity(const PciIdentity& id,
                                                 std::uint16_t expected_vendor,
                                                 std::uint16_t expected_device) {
  std::vector<Diagnostic> out;
  if (id.vendor_id == 0xFFFF || id.device_id == 0xFFFF)
    out.push_back({Severity::Error, "pci.id.absent",
                   "vendor/device 0xFFFF indicates no device responded"});
  if (expected_vendor != 0 && id.vendor_id != expected_vendor)
    out.push_back({Severity::Error, "pci.id.vendor_mismatch", "vendor ID mismatch"});
  if (expected_device != 0 && id.device_id != expected_device)
    out.push_back({Severity::Error, "pci.id.device_mismatch", "device ID mismatch"});
  if (id.class_code != 0x03)
    out.push_back({Severity::Warning, "pci.id.not_display_class",
                   "class code is not 0x03 (display controller)"});
  if (id.subsystem_vendor_id == 0 && id.subsystem_id == 0)
    out.push_back({Severity::Warning, "pci.id.no_subsystem",
                   "subsystem IDs are zero; board identity is unconfirmed"});
  return out;
}

// --------------------------------------------------------------- EDID ----
struct EdidInfo {
  std::string manufacturer; // 3-letter PNP ID decoded from bytes 8-9
  std::uint16_t product_code = 0;
  std::uint32_t serial = 0;
  std::uint8_t week = 0;
  int year = 0; // 1990 + byte 17
  std::uint8_t version = 0;
  std::uint8_t revision = 0;
  std::uint8_t extension_count = 0;
  // First detailed timing descriptor, when present (pixel clock != 0).
  bool has_detailed_timing = false;
  std::uint32_t pixel_clock_khz = 0;
  std::uint16_t h_active = 0;
  std::uint16_t v_active = 0;
};

struct EdidResult {
  std::optional<EdidInfo> info;
  std::vector<Diagnostic> diagnostics;
};

// Parse one 128-byte EDID base block from an already-captured buffer.
inline EdidResult parse_edid_base(const std::uint8_t* data, std::size_t len) {
  EdidResult r;
  if (data == nullptr || len < 128) {
    r.diagnostics.push_back({Severity::Error, "edid.truncated",
                             "EDID base block needs 128 bytes"});
    return r;
  }
  static constexpr std::array<std::uint8_t, 8> kHeader = {0x00, 0xFF, 0xFF, 0xFF,
                                                          0xFF, 0xFF, 0xFF, 0x00};
  for (std::size_t i = 0; i < kHeader.size(); ++i) {
    if (data[i] != kHeader[i]) {
      r.diagnostics.push_back({Severity::Error, "edid.bad_header",
                               "EDID header pattern mismatch"});
      return r;
    }
  }
  std::uint32_t sum = 0;
  for (int i = 0; i < 128; ++i) sum += data[i];
  if ((sum & 0xFF) != 0)
    r.diagnostics.push_back({Severity::Error, "edid.bad_checksum",
                             "EDID block checksum does not sum to zero"});
  EdidInfo info;
  const std::uint16_t mfr = static_cast<std::uint16_t>((data[8] << 8) | data[9]);
  const int a = (mfr >> 10) & 0x1F, b = (mfr >> 5) & 0x1F, c = mfr & 0x1F;
  auto letter = [](int v) { return (v >= 1 && v <= 26) ? static_cast<char>('A' + v - 1) : '?'; };
  info.manufacturer = {letter(a), letter(b), letter(c)};
  if (a == 0 || b == 0 || c == 0 || a > 26 || b > 26 || c > 26)
    r.diagnostics.push_back({Severity::Warning, "edid.manufacturer_suspect",
                             "manufacturer ID letters out of range"});
  info.product_code = static_cast<std::uint16_t>(data[10] | (data[11] << 8));
  info.serial = static_cast<std::uint32_t>(data[12]) |
                (static_cast<std::uint32_t>(data[13]) << 8) |
                (static_cast<std::uint32_t>(data[14]) << 16) |
                (static_cast<std::uint32_t>(data[15]) << 24);
  info.week = data[16];
  info.year = 1990 + data[17];
  info.version = data[18];
  info.revision = data[19];
  if (info.version != 1)
    r.diagnostics.push_back({Severity::Warning, "edid.version_unusual",
                             "EDID version is not 1.x"});
  info.extension_count = data[126];
  // First descriptor at offset 54: detailed timing iff pixel clock != 0.
  const std::uint16_t pclk_10khz = static_cast<std::uint16_t>(data[54] | (data[55] << 8));
  if (pclk_10khz != 0) {
    info.has_detailed_timing = true;
    info.pixel_clock_khz = static_cast<std::uint32_t>(pclk_10khz) * 10u;
    info.h_active = static_cast<std::uint16_t>(data[56] | ((data[58] & 0xF0) << 4));
    info.v_active = static_cast<std::uint16_t>(data[59] | ((data[61] & 0xF0) << 4));
    if (info.h_active == 0 || info.v_active == 0)
      r.diagnostics.push_back({Severity::Warning, "edid.timing_zero_active",
                               "detailed timing has zero active dimension"});
  }
  r.info = info;
  return r;
}

// ---------------------------------------------------------------- DDC ----
// Plan (never execute) an EDID read over DDC: 7-bit address 0x50, optional
// segment pointer 0x30 for E-DDC. A plan is split so no chunk crosses a
// 256-byte segment boundary. Planning only; a transport must be qualified
// separately before any real bus transaction.
struct DdcChunk {
  std::uint8_t segment = 0; // E-DDC segment (128-byte block pairs)
  std::uint8_t offset = 0;  // offset within the 256-byte segment window
  std::uint16_t length = 0;
};

struct DdcPlan {
  std::vector<DdcChunk> chunks;
  std::vector<Diagnostic> diagnostics;
};

inline DdcPlan plan_ddc_edid_read(std::uint32_t total_bytes, std::uint16_t max_chunk) {
  DdcPlan plan;
  if (total_bytes == 0 || total_bytes % 128 != 0)
    plan.diagnostics.push_back({Severity::Error, "ddc.bad_length",
                                "EDID read length must be a nonzero multiple of 128"});
  if (max_chunk == 0)
    plan.diagnostics.push_back({Severity::Error, "ddc.bad_chunk", "max_chunk must be > 0"});
  if (has_error(plan.diagnostics)) return plan;
  std::uint32_t done = 0;
  while (done < total_bytes) {
    const std::uint32_t seg = done / 256;
    if (seg > 0xFF) {
      plan.diagnostics.push_back({Severity::Error, "ddc.segment_overflow",
                                  "read exceeds E-DDC segment range"});
      plan.chunks.clear();
      return plan;
    }
    const std::uint32_t in_seg = done % 256;
    std::uint32_t n = total_bytes - done;
    if (n > max_chunk) n = max_chunk;
    if (n > 256 - in_seg) n = 256 - in_seg;
    plan.chunks.push_back({static_cast<std::uint8_t>(seg),
                           static_cast<std::uint8_t>(in_seg),
                           static_cast<std::uint16_t>(n)});
    done += n;
  }
  return plan;
}

// ---------------------------------------------------------------- HPD ----
// Hot-plug-detect debounce over already-captured samples. A level change is
// only accepted after it stays stable for `stable_ms`; shorter excursions
// are reported as glitches. Non-monotonic timestamps are an error.
struct HpdSample {
  std::uint64_t t_ms = 0;
  bool asserted = false;
};

struct HpdEvent {
  std::uint64_t t_ms = 0; // time the new level was first seen
  bool asserted = false;
};

struct HpdResult {
  std::vector<HpdEvent> events;   // accepted transitions (incl. initial)
  std::size_t glitches = 0;       // rejected short excursions
  std::vector<Diagnostic> diagnostics;
};

inline HpdResult debounce_hpd(const std::vector<HpdSample>& samples, std::uint64_t stable_ms) {
  HpdResult r;
  if (samples.empty()) {
    r.diagnostics.push_back({Severity::Warning, "hpd.no_samples", "no HPD samples"});
    return r;
  }
  for (std::size_t i = 1; i < samples.size(); ++i) {
    if (samples[i].t_ms < samples[i - 1].t_ms) {
      r.diagnostics.push_back({Severity::Error, "hpd.non_monotonic_time",
                               "HPD sample timestamps go backwards"});
      return r;
    }
  }
  bool current = samples[0].asserted;
  r.events.push_back({samples[0].t_ms, current});
  std::size_t i = 1;
  while (i < samples.size()) {
    if (samples[i].asserted == current) { ++i; continue; }
    const std::uint64_t start = samples[i].t_ms;
    const bool level = samples[i].asserted;
    std::size_t j = i;
    while (j < samples.size() && samples[j].asserted == level) ++j;
    const std::uint64_t end = (j < samples.size()) ? samples[j].t_ms : samples.back().t_ms;
    if (end - start >= stable_ms) {
      current = level;
      r.events.push_back({start, level});
    } else {
      ++r.glitches;
    }
    i = j;
  }
  return r;
}

// ------------------------------------------------- install / rollback ----
// Decision logic only. Nothing here stages, installs, removes, or reboots
// anything; it answers "would this plan be allowed to proceed" so the
// safety gates are testable offline before any lab procedure exists.
struct InstallPlan {
  bool lab_opt_in = false;             // explicit lab-only acknowledgement
  std::size_t target_device_count = 0; // present devices matching the target
  bool fallback_display_present = false; // e.g. AMD primary stays usable
  bool oem_driver_exported = false;      // original driver backed up first
  bool certificate_trust_checked = false;
  bool package_staged = false;
  bool vbios_flash_requested = false; // always denied in this project phase
  bool reboot_requested = false;      // never automatic
  std::string staged_package_id;
  std::string rollback_package_id; // must name the exported OEM package
};

struct GateDecision {
  bool allowed = false;
  std::vector<Diagnostic> diagnostics;
};

inline GateDecision evaluate_install_plan(const InstallPlan& p) {
  GateDecision d;
  auto deny = [&](const char* code, const char* msg) {
    d.diagnostics.push_back({Severity::Error, code, msg});
  };
  if (p.vbios_flash_requested)
    deny("install.vbios_flash_denied", "VBIOS flashing is out of scope and always denied");
  if (!p.lab_opt_in)
    deny("install.no_lab_opt_in", "explicit lab-only opt-in is required");
  if (p.target_device_count != 1)
    deny("install.target_count", "exactly one matching target device is required");
  if (!p.fallback_display_present)
    deny("install.no_fallback_display", "a working fallback primary display is required");
  if (!p.oem_driver_exported)
    deny("install.oem_not_exported", "export the original OEM driver before staging");
  if (!p.certificate_trust_checked)
    deny("install.trust_not_checked", "check machine certificate trust before staging");
  if (!p.package_staged)
    deny("install.not_staged", "package must be staged before any binding attempt");
  if (p.rollback_package_id.empty())
    deny("install.no_rollback_package", "a named rollback (exported OEM) package is required");
  if (!p.staged_package_id.empty() && p.staged_package_id == p.rollback_package_id)
    deny("install.rollback_is_staged_package",
         "rollback package must differ from the staged diagnostic package");
  if (p.reboot_requested)
    d.diagnostics.push_back({Severity::Warning, "install.reboot_not_automatic",
                             "reboot is never automatic; operator decides"});
  d.allowed = !has_error(d.diagnostics);
  return d;
}

// Rollback is allowed only back to the exported OEM package, and only when
// the device currently bound is the one the plan targeted.
struct RollbackPlan {
  std::string exported_oem_package_id;
  std::string requested_package_id;
  std::size_t target_device_count = 0;
  bool fallback_display_present = false;
};

inline GateDecision evaluate_rollback_plan(const RollbackPlan& p) {
  GateDecision d;
  auto deny = [&](const char* code, const char* msg) {
    d.diagnostics.push_back({Severity::Error, code, msg});
  };
  if (p.exported_oem_package_id.empty())
    deny("rollback.no_export", "no exported OEM package is recorded");
  if (p.requested_package_id != p.exported_oem_package_id)
    deny("rollback.package_mismatch",
         "rollback may only restore the exported OEM package");
  if (p.target_device_count != 1)
    deny("rollback.target_count", "exactly one matching target device is required");
  if (!p.fallback_display_present)
    deny("rollback.no_fallback_display", "a working fallback primary display is required");
  d.allowed = !has_error(d.diagnostics);
  return d;
}

// ------------------------------------------------------------- CHL8266 ----
// Read-only research interface for the CHL8266 voltage controller.
// See docs/CHL8266-I2C-READONLY.md. This section defines types and pure
// decoders only. There is deliberately NO bus transport here, and writes
// are unrepresentable as an allowed operation: the allowlist check rejects
// every non-read operation and every register the caller has not explicitly
// allowlisted from verified research. The default (empty) allowlist denies
// all registers.
namespace chl8266 {

inline constexpr std::uint8_t kI2cAddress7Bit = 0x46; // as observed via HWiNFO/NVAPI research

enum class Op { Read, Write };

struct RegisterAccess {
  Op op = Op::Read;
  std::uint8_t reg = 0;
};

// `allowlisted_regs` must come from verified register research; pass an
// empty list (the default posture) to deny everything.
inline GateDecision check_access(const RegisterAccess& a,
                                 const std::vector<std::uint8_t>& allowlisted_regs) {
  GateDecision d;
  if (a.op != Op::Read)
    d.diagnostics.push_back({Severity::Error, "chl8266.write_denied",
                             "CHL8266 access is read-only; writes are denied"});
  bool listed = false;
  for (std::uint8_t r : allowlisted_regs)
    if (r == a.reg) listed = true;
  if (!listed)
    d.diagnostics.push_back({Severity::Error, "chl8266.register_not_allowlisted",
                             "register is not on the verified read allowlist"});
  d.allowed = !has_error(d.diagnostics);
  return d;
}

// PMBus LINEAR11 decode: value = mantissa * 2^exponent, where the 16-bit
// word holds a signed 5-bit exponent (bits 15:11) and signed 11-bit
// mantissa (bits 10:0). Pure arithmetic on a captured word.
inline double decode_linear11(std::uint16_t word) {
  std::int32_t exp = static_cast<std::int32_t>(word >> 11);
  if (exp & 0x10) exp -= 0x20;
  std::int32_t mant = static_cast<std::int32_t>(word & 0x7FF);
  if (mant & 0x400) mant -= 0x800;
  double v = static_cast<double>(mant);
  if (exp >= 0)
    for (std::int32_t i = 0; i < exp; ++i) v *= 2.0;
  else
    for (std::int32_t i = 0; i < -exp; ++i) v /= 2.0;
  return v;
}

// Scaling is explicit, never silent. Raw captured values stay primary;
// a scaled view requires the caller to state the factor (the x5 vs x10
// CHL8266 current/power question is unresolved, so no default is baked in).
struct ScaledReading {
  double raw = 0.0;
  std::optional<double> scaled; // present only when a factor was supplied
};

inline ScaledReading scale_reading(double raw, std::optional<double> factor) {
  ScaledReading s;
  s.raw = raw;
  if (factor.has_value() && *factor > 0.0) s.scaled = raw * *factor;
  return s;
}

} // namespace chl8266

} // namespace ferrox::v060
