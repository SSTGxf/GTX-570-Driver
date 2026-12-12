#include "gtx570/gf110_probe.h"
#include "check.h"

int main()
{
    constexpr unsigned bar = 0xf0000000;
    constexpr auto cpu = 0x1e0000000ull;
    FERROX_RANGE ranges[] = {{bar, 4096, 0, 0}, {cpu, 0x1000000, 1, 0}};
    CHECK(ferrox_bar0(bar, cpu, ranges, 2) == &ranges[1]);
    CHECK(!ferrox_bar0(bar, bar, ranges, 2)); // raw-address decoy
    CHECK(!ferrox_bar0(bar, cpu + 4096, ranges, 2));
    CHECK(!ferrox_bar0(bar, cpu, ranges, FERROX_MAX_RANGES + 1));
    CHECK(!ferrox_bar0(0, cpu, ranges, 2));
    for (unsigned flags = 1; flags < 4096; ++flags)
        CHECK(!ferrox_bar0(bar | flags, cpu, ranges, 2));
    ranges[0] = ranges[1];
    CHECK(!ferrox_bar0(bar, cpu, ranges, 2));
    ranges[0].start -= 4096;
    CHECK(!ferrox_bar0(bar, cpu, ranges, 2));
    ranges[0] = {cpu + 1, 4096, 1, 0};
    CHECK(!ferrox_bar0(bar, cpu + 1, ranges, 1));
    ranges[0] = {cpu, 4095, 1, 0};
    CHECK(!ferrox_bar0(bar, cpu, ranges, 1));
    ranges[0].length = 4097;
    CHECK(!ferrox_bar0(bar, cpu, ranges, 1));
    ranges[0].length = 8192;
    CHECK(!ferrox_bar0(0xfffff000, cpu, ranges, 1));
    ranges[0].start = FERROX_PA_MAX - 4095;
    CHECK(!ferrox_bar0(bar, ranges[0].start, ranges, 1));
    ranges[0].length = 4096;
    CHECK(ferrox_bar0(0xfffff000, ranges[0].start, ranges, 1));

    unsigned char config[256]{};
    config[64] = 5; config[65] = 128; config[128] = 1;
    CHECK(ferrox_d0(config, 256, 64));
    for (unsigned char state = 1; state <= 3; ++state) {
        config[132] = state;
        CHECK(!ferrox_d0(config, 256, 64));
    }
    config[132] = 0;
    CHECK(!ferrox_d0(config, 255, 64));
    CHECK(!ferrox_d0(config, 256, 0));
    CHECK(!ferrox_d0(config, 256, 65));
    config[129] = 64;
    CHECK(!ferrox_d0(config, 256, 64));
    config[129] = 132;
    CHECK(!ferrox_d0(config, 256, 64));
    config[129] = 160; config[160] = 1;
    CHECK(!ferrox_d0(config, 256, 64));
    config[252] = 1;
    CHECK(!ferrox_d0(config, 256, 252));
    return 0;
}
