// Ferrox v0.6.0 offline diagnostics tests (Project Genesis 2027, Worker 06).
// Standalone: g++ -std=c++20 -Iinclude tests/v060_offline.cpp -o v060_tests
// No hardware access. Exit code 0 = all checks passed.
#include "gtx570/v060_offline.h"

#include <cmath>
#include <cstdio>

using namespace ferrox::v060;

static int failures = 0;
static int checks = 0;
#define CHECK(cond)                                                     \
  do {                                                                  \
    ++checks;                                                           \
    if (!(cond)) {                                                      \
      ++failures;                                                       \
      std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);       \
    }                                                                   \
  } while (0)

static bool has_code(const std::vector<Diagnostic>& d, const char* code) {
  for (const auto& x : d)
    if (std::string(x.code) == code) return true;
  return false;
}

static void test_pci() {
  // Well-formed set: 64-bit BAR0 + consumed BAR1, 32-bit BAR2, empty rest.
  std::vector<PciBar> good = {
      {0xF0000000ull, 0x1000000, false, true, false, true},
      {0, 0, false, false, false, false},
      {0xE0000000ull, 0x800000, false, false, true, true},
      {0, 0, false, false, false, false},
  };
  CHECK(!has_error(validate_bar_set(good)));

  // Overlap.
  auto overlap = good;
  overlap[2].base = 0xF0800000ull;
  CHECK(has_code(validate_bar_set(overlap), "pci.bar.overlap"));

  // Misaligned base.
  auto mis = good;
  mis[2].base = 0xE0001000ull;
  CHECK(has_code(validate_bar_set(mis), "pci.bar.base_misaligned"));

  // Non-power-of-two size.
  auto npot = good;
  npot[2].size = 0x300000;
  CHECK(has_code(validate_bar_set(npot), "pci.bar.size_not_power_of_two"));

  // Upper slot of a 64-bit BAR in use.
  auto upper = good;
  upper[1] = {0xD0000000ull, 0x1000, false, false, false, true};
  CHECK(has_code(validate_bar_set(upper), "pci.bar.64bit_upper_slot_in_use"));

  // I/O BAR cannot be prefetchable; I/O and MMIO ranges may coincide.
  std::vector<PciBar> io = {{0x1000, 0x80, true, false, true, true}};
  CHECK(has_code(validate_bar_set(io), "pci.bar.io_prefetchable"));
  std::vector<PciBar> mixed = {{0x1000, 0x80, true, false, false, true},
                               {0x1000, 0x1000, false, false, false, true}};
  CHECK(!has_code(validate_bar_set(mixed), "pci.bar.overlap"));

  // Identity: absent device, mismatch, non-display class, missing subsystem.
  PciIdentity absent{0xFFFF, 0xFFFF, 0, 0, 0, 0x03, 0};
  CHECK(has_code(validate_identity(absent, 0, 0), "pci.id.absent"));
  PciIdentity id{0x10DE, 0x1081, 0x3842, 0x1580, 0xA1, 0x03, 0x00};
  CHECK(!has_error(validate_identity(id, 0x10DE, 0x1081)));
  CHECK(has_code(validate_identity(id, 0x10DE, 0x1200), "pci.id.device_mismatch"));
  PciIdentity no_sub = id;
  no_sub.subsystem_vendor_id = 0;
  no_sub.subsystem_id = 0;
  CHECK(has_code(validate_identity(no_sub, 0, 0), "pci.id.no_subsystem"));
}

static std::array<std::uint8_t, 128> make_edid() {
  std::array<std::uint8_t, 128> e{};
  e[0] = 0x00; e[1] = 0xFF; e[2] = 0xFF; e[3] = 0xFF;
  e[4] = 0xFF; e[5] = 0xFF; e[6] = 0xFF; e[7] = 0x00;
  // Manufacturer "ABC": A=1,B=2,C=3 -> (1<<10)|(2<<5)|3 = 0x0443
  e[8] = 0x04; e[9] = 0x43;
  e[10] = 0x34; e[11] = 0x12;              // product 0x1234
  e[12] = 0x78; e[13] = 0x56; e[14] = 0x34; e[15] = 0x12; // serial
  e[16] = 12; e[17] = 34;                  // week 12, 2024
  e[18] = 1; e[19] = 4;                    // EDID 1.4
  // Detailed timing at 54: 148.50 MHz, 1920x1080 active.
  e[54] = 0x02; e[55] = 0x3A;              // 14850 * 10 kHz
  e[56] = 0x80; e[57] = 0x18; e[58] = 0x71; // h_active 1920
  e[59] = 0x38; e[60] = 0x2D; e[61] = 0x40; // v_active 1080
  e[126] = 1;                              // one extension
  std::uint32_t sum = 0;
  for (int i = 0; i < 127; ++i) sum += e[i];
  e[127] = static_cast<std::uint8_t>((256 - (sum & 0xFF)) & 0xFF);
  return e;
}

static void test_edid_ddc_hpd() {
  auto e = make_edid();
  auto r = parse_edid_base(e.data(), e.size());
  CHECK(r.info.has_value());
  CHECK(!has_error(r.diagnostics));
  CHECK(r.info->manufacturer == "ABC");
  CHECK(r.info->product_code == 0x1234);
  CHECK(r.info->serial == 0x12345678u);
  CHECK(r.info->year == 2024 && r.info->week == 12);
  CHECK(r.info->version == 1 && r.info->revision == 4);
  CHECK(r.info->extension_count == 1);
  CHECK(r.info->has_detailed_timing);
  CHECK(r.info->pixel_clock_khz == 148500u);
  CHECK(r.info->h_active == 1920 && r.info->v_active == 1080);

  // Corrupt checksum and header and truncation are errors, not crashes.
  auto bad = e; bad[20] ^= 0x01;
  CHECK(has_code(parse_edid_base(bad.data(), bad.size()).diagnostics, "edid.bad_checksum"));
  auto badh = e; badh[1] = 0x00;
  CHECK(has_code(parse_edid_base(badh.data(), badh.size()).diagnostics, "edid.bad_header"));
  CHECK(has_code(parse_edid_base(e.data(), 64).diagnostics, "edid.truncated"));
  CHECK(has_code(parse_edid_base(nullptr, 0).diagnostics, "edid.truncated"));

  // DDC plan: 256 bytes in 128-byte chunks stays in segment 0.
  auto p1 = plan_ddc_edid_read(256, 128);
  CHECK(!has_error(p1.diagnostics));
  CHECK(p1.chunks.size() == 2);
  CHECK(p1.chunks[0].segment == 0 && p1.chunks[0].offset == 0);
  CHECK(p1.chunks[1].segment == 0 && p1.chunks[1].offset == 128);
  // 512 bytes crosses into segment 1; no chunk crosses a segment boundary.
  auto p2 = plan_ddc_edid_read(512, 200);
  CHECK(!has_error(p2.diagnostics));
  for (const auto& c : p2.chunks) CHECK(c.offset + c.length <= 256);
  CHECK(p2.chunks.back().segment == 1);
  // Bad lengths rejected.
  CHECK(has_error(plan_ddc_edid_read(100, 128).diagnostics));
  CHECK(has_error(plan_ddc_edid_read(0, 128).diagnostics));
  CHECK(has_error(plan_ddc_edid_read(128, 0).diagnostics));

  // HPD: initial low, 5 ms glitch rejected, stable assertion accepted.
  std::vector<HpdSample> s = {{0, false}, {100, true}, {105, false},
                              {200, true}, {260, true}, {400, false}, {470, false}};
  auto h = debounce_hpd(s, 50);
  CHECK(!has_error(h.diagnostics));
  CHECK(h.glitches == 1);
  CHECK(h.events.size() == 3);
  CHECK(h.events[0].asserted == false);
  CHECK(h.events[1].asserted == true && h.events[1].t_ms == 200);
  CHECK(h.events[2].asserted == false && h.events[2].t_ms == 400);
  // Non-monotonic time and empty input.
  std::vector<HpdSample> nm = {{10, false}, {5, true}};
  CHECK(has_code(debounce_hpd(nm, 50).diagnostics, "hpd.non_monotonic_time"));
  CHECK(has_code(debounce_hpd({}, 50).diagnostics, "hpd.no_samples"));
}

static void test_install_rollback() {
  InstallPlan good;
  good.lab_opt_in = true;
  good.target_device_count = 1;
  good.fallback_display_present = true;
  good.oem_driver_exported = true;
  good.certificate_trust_checked = true;
  good.package_staged = true;
  good.staged_package_id = "ferrox-diag-0.6.0";
  good.rollback_package_id = "oem-export-391.35";
  CHECK(evaluate_install_plan(good).allowed);

  // Each missing gate denies, with its own code.
  InstallPlan p = good; p.vbios_flash_requested = true;
  auto d = evaluate_install_plan(p);
  CHECK(!d.allowed && has_code(d.diagnostics, "install.vbios_flash_denied"));
  p = good; p.lab_opt_in = false;
  CHECK(has_code(evaluate_install_plan(p).diagnostics, "install.no_lab_opt_in"));
  p = good; p.target_device_count = 2;
  CHECK(has_code(evaluate_install_plan(p).diagnostics, "install.target_count"));
  p = good; p.target_device_count = 0;
  CHECK(!evaluate_install_plan(p).allowed);
  p = good; p.fallback_display_present = false;
  CHECK(has_code(evaluate_install_plan(p).diagnostics, "install.no_fallback_display"));
  p = good; p.oem_driver_exported = false;
  CHECK(has_code(evaluate_install_plan(p).diagnostics, "install.oem_not_exported"));
  p = good; p.certificate_trust_checked = false;
  CHECK(has_code(evaluate_install_plan(p).diagnostics, "install.trust_not_checked"));
  p = good; p.package_staged = false;
  CHECK(has_code(evaluate_install_plan(p).diagnostics, "install.not_staged"));
  p = good; p.rollback_package_id = p.staged_package_id;
  CHECK(has_code(evaluate_install_plan(p).diagnostics, "install.rollback_is_staged_package"));
  // Reboot request warns but does not by itself deny.
  p = good; p.reboot_requested = true;
  d = evaluate_install_plan(p);
  CHECK(d.allowed && has_code(d.diagnostics, "install.reboot_not_automatic"));

  RollbackPlan rb{"oem-export-391.35", "oem-export-391.35", 1, true};
  CHECK(evaluate_rollback_plan(rb).allowed);
  rb.requested_package_id = "ferrox-diag-0.6.0";
  CHECK(has_code(evaluate_rollback_plan(rb).diagnostics, "rollback.package_mismatch"));
  rb = {"", "", 1, true};
  CHECK(has_code(evaluate_rollback_plan(rb).diagnostics, "rollback.no_export"));
}

static void test_chl8266() {
  using namespace chl8266;
  CHECK(kI2cAddress7Bit == 0x46);
  // Default empty allowlist denies every register, read or write.
  CHECK(!check_access({Op::Read, 0x00}, {}).allowed);
  CHECK(has_code(check_access({Op::Read, 0x00}, {}).diagnostics,
                 "chl8266.register_not_allowlisted"));
  // Writes are denied even for an allowlisted register.
  auto w = check_access({Op::Write, 0x10}, {0x10});
  CHECK(!w.allowed && has_code(w.diagnostics, "chl8266.write_denied"));
  // Allowlisted read is the only allowed shape.
  CHECK(check_access({Op::Read, 0x10}, {0x10, 0x11}).allowed);

  // LINEAR11: exponent 0, mantissa 100 -> 100; exponent -2, mantissa 100 -> 25;
  // negative mantissa sign-extends.
  CHECK(std::fabs(decode_linear11(100) - 100.0) < 1e-9);
  std::uint16_t neg_exp = static_cast<std::uint16_t>(((0x1E) << 11) | 100); // exp = -2
  CHECK(std::fabs(decode_linear11(neg_exp) - 25.0) < 1e-9);
  std::uint16_t neg_mant = static_cast<std::uint16_t>(0x800 - 50); // mantissa -50, exp 0
  CHECK(std::fabs(decode_linear11(neg_mant) + 50.0) < 1e-9);

  // Scaling is explicit: no factor -> no scaled value; raw always preserved.
  auto raw_only = scale_reading(1.5, std::nullopt);
  CHECK(raw_only.raw == 1.5 && !raw_only.scaled.has_value());
  auto scaled = scale_reading(1.5, 10.0);
  CHECK(scaled.scaled.has_value() && *scaled.scaled == 15.0);
  CHECK(!scale_reading(1.5, 0.0).scaled.has_value());
}

int main() {
  test_pci();
  test_edid_ddc_hpd();
  test_install_rollback();
  test_chl8266();
  std::printf("v060_offline: %d checks, %d failures\n", checks, failures);
  return failures == 0 ? 0 : 1;
}
