# mipi-dbi-bitbang-multiport-lut-repro

Reproduction and build-size demonstration for a fix to Zephyr's
`drivers/mipi_dbi/mipi_dbi_bitbang.c` byte-write LUT fast path.

## Background

The bitbang driver's byte-write fast path (a precomputed 256-entry LUT used
via a single `gpio_port_set_masked()` call) only applies when all 8 data-bus
pins share one GPIO controller. Boards that split the bus across more than
one controller (no single port with 8 free contiguous pins) fall back to
the fully generic path: one `gpio_pin_set_dt()` call per pin, per byte
written, run synchronously inside every LVGL flush.

This repository builds an `mps2/an385` (QEMU-able Cortex-M3) app with a
`zephyr,mipi-dbi-bitbang` bus (a pure GPIO bit-bang bus, so no real
SPI/panel hardware is needed) to produce concrete before/after build-size
numbers for the fix, on both a single-port devicetree (the common case,
`app/boards/mps2_an385.overlay`) and a 2-port split devicetree
(`app/boards/mps2_an385_2port_split.overlay`, mirroring a real downstream
out-of-tree board's actual GPIOD/GPIOE 4+4 split).

## Reproducing

```shell
west init -m https://github.com/ndoo/mipi-dbi-bitbang-multiport-lut-repro --mr main workspace
cd workspace
west update
west build -b mps2/an385 mipi-dbi-bitbang-multiport-lut-repro/app
```

This builds against unmodified Zephyr `main` (`drivers/mipi_dbi/mipi_dbi_bitbang.c`
confirmed unchanged from commit `ac620cbd62f8` through current `main` at
`e201b84b04e4`). To build the 2-port split devicetree instead:

```shell
west build -b mps2/an385 mipi-dbi-bitbang-multiport-lut-repro/app \
    -- -DEXTRA_DTC_OVERLAY_FILE=boards/mps2_an385_2port_split.overlay
```

To confirm the fix, point the `zephyr` project's `revision` in `west.yml` at
`ndoo/zephyr`'s `fix/mipi-dbi-bitbang-multiport-lut` branch and `west update`
again, then rebuild both.

## Results

Measured locally (`arm-zephyr-eabi-size` on the resulting `zephyr.elf`,
`mps2/an385`, `zephyr` SDK toolchain):

| Build                                   | text  | data | bss  |
|------------------------------------------|-------|------|------|
| unpatched `main`, single-port overlay     | 15820 |  176 | 5987 |
| fixed, single-port overlay (K=1)          | 15872 |  176 | 5979 |
| fixed, 2-port split overlay (K=2)         | 16896 |  176 | 5979 |

Single-port (K=1, the common case today): flash (`text`) grows by 52 bytes
(noise -- the small fixed array-of-pointers in `struct
mipi_dbi_bitbang_config` replacing the old single inline table field), and
RAM (`data`+`bss`) *improves* by 8 bytes, because the old
`single_port`/`data_port` runtime fields in `struct mipi_dbi_bitbang_data`
are removed entirely -- this version never touches that struct beyond the
mutex.

2-port split (K=2): flash grows by exactly 1024 bytes over the K=1 fixed
build -- one real additional 256-entry `uint32_t` table
(`mipi_dbi_bitbang_lut_0_4`, confirmed via `nm --size-sort` on the ELF,
alongside `mipi_dbi_bitbang_lut_0_0` for the first group) for the second
GPIO controller this instance's pins actually span. RAM is unchanged from
the K=1 fixed build. Before this fix, a 2-port board received zero benefit
from the LUT at all and fell back to the fully generic per-pin path.

This confirms the core "no regression" claim: an instance's flash cost is
exactly K x 1KB (K = the number of distinct GPIO controllers *that
instance's* pins actually span), never padded to a build-wide worst case,
and RAM cost is now constant (and slightly improved) regardless of K.

## Test coverage

Separately from the build-size numbers above, the PR also adds Twister
coverage for this driver under `tests/drivers/mipi_dbi/api/` (previously
only the RP2040 PIO driver was tested there) -- a single-port and a 2-port
split scenario, both on `native_sim` rather than `mps2/an385`, since
`native_sim` is the conventional target for driver-level Twister tests
(`native_sim` doesn't have a real flash/RAM split, which is why the size
numbers in this repo are still measured on `mps2/an385` instead). Both
scenarios pass; see the PR for details.

## Upstream PR

https://github.com/zephyrproject-rtos/zephyr/pull/115161 (draft)
