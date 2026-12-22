# Development workflow

This is the day-to-day loop for firmware work. Command details live in the
[Tooling guide](../tools/README.md); firmware layout and runtime behavior live
in the [Firmware developer guide](../firmware/README.md).

## Setup

- Linux host (the tooling CLI uses sysfs and `termios`; Windows support is
  deferred)
- Python 3.11+
- Clang 16 and `ld.lld` for `thumbv6m-none-eabi` (`OPENLCR_CLANG` /
  `OPENLCR_LLD` overrides; Xilinx Vivado 2025.2 is auto-detected)
- `gcc` optional for the host C logic test

Run the baseline checks:

```bash
make test
make build
```

`make test` runs the host C logic test when `gcc` is available and the
firmware build/packaging tests when Clang/LLD are available.

## Change loop

1. Edit sources under `firmware/c/`; keep changes scoped to one behavior or fix.
2. Add or update tests in `tests/` when behavior, layout or parsing changes.
3. Run `make test`.
4. Build and inspect:

   ```bash
   make build
   python3 tools/openlcr.py inspect artifacts/openlcr.bin
   ```

   Use `python3 tools/openlcr.py build /tmp/openlcr-dev` for throwaway output.

5. Package and validate the flash plan without hardware:

   ```bash
   make package
   python3 tools/openlcr.py flash artifacts/openlcr.bin --dry-run
   ```

6. Update docs when commands, memory layout, record format or behavior change.
   `make test` also checks relative Markdown links and that every document
   under `docs/` is listed in [docs/README.md](README.md).
7. Validate on a confirmed test unit using the
   [recovery instructions](recovery.md) before describing a hardware-dependent
   change as verified.

Flashing is never automatic and never part of `make`; it always requires an
explicit `--port` and `--confirm-test-device`.

## Build constraints

- Application window is `0x08001800–0x0800FE00` (58,880 B). The linker and
  `tools/builder.py` reject overflow; check `openlcr.py inspect` after each
  build for current usage and free bytes.
- Persistence page is `0x0800FE00–0x08010000`; never link code there or change
  the record layout without updating the format version and docs.
- No libc/libgcc and no initialized writable data: writable statics must be
  zero-initialized (`.bss`); the linker rejects non-empty `.data`. SRAM must
  stay below `0x200018C8`.
- Sources and headers are resolved by basename: avoid duplicate `.c`/`.h`
  basenames. Source link order is sorted by basename so folder moves stay
  byte-identical.
- New sources compile with `-Os` by default. Add UI/logic modules (including
  probe/calibration/board/ADC helpers) to `oz_files` in `tools/builder.py` for
  `-Oz`; keep cycle/timing-sensitive acquisition/timing-capture drivers at
  `-Os` (the LCD uses SysTick delays and is safe to compress).
- Keep one standard profile. Optional or hardware-dependent features belong
  behind compile-time switches such as `OPENLCR_FEATURE_SERIAL_DIAG` in
  `firmware/c/include/config.h` or in a separate branch, not as a second flash
  layout. Runtime user defaults (for example `OPENLCR_DEFAULT_BUZZER_ON`) live
  in `config.h`; the menu and buzzer are always compiled.

## Version and release updates

`OPENLCR_VERSION` lives in `firmware/c/include/config.h`. Build outputs use the
fixed `artifacts/` directory and are overwritten on each build; there is no
separate build-label directory to bump.

When cutting a new release:

1. Update `OPENLCR_VERSION` and version/feature assertions in
   `tests/test_firmware.py`.
2. Reproduce with a pinned date, for example:
   `python3 tools/openlcr.py build artifacts --build-date "Dec 21 2026"`.
3. Record raw size, reset address, SHA-256, free space, carrier size/SHA-256
   and `.bss` size in `README.md`, `firmware/README.md`,
   `docs/project/roadmap.md` and `docs/firmware/memory-map.md` where stated.
4. Run `make test`, then
   `python3 tools/openlcr.py flash artifacts/openlcr.bin --dry-run`.
5. Update `docs/project/roadmap.md` deferred and verified items as appropriate.

## Commit naming and scope

- Use a concise imperative subject in sentence case, with no trailing period
  and no `Release` prefix, for example `Fix Zener idle alignment`,
  `Simplify DHT reading` or `Document commit naming guidelines`.
- Keep the subject under about 72 characters. Put what changed and why in the
  body, including test results or firmware size/hash notes when relevant.
- Prefer small focused commits: one behavior change, bug fix, refactor or doc
  update per commit. Keep tests and docs for the change in the same commit or
  an immediately following one.
- Do not mix formatting, renames or file moves with behavior changes.
- Leave the working tree clean and `make test` passing before handing off.
- Start from [docs/README.md](README.md); component guides live in
  `firmware/README.md` and `tools/README.md`.

### Version and release commits

- A version commit uses exactly the subject `OpenLCR vX.Y.Z`, for example
  `OpenLCR v0.15.0`.
- A version commit contains **only** release metadata and version bumps:
  `OPENLCR_VERSION`, version assertions, current artifact size/reset/SHA-256/
  free-space/`.bss`/carrier values and current-state documentation. It must not
  contain feature work, bug fixes, refactors or unrelated docs/tests.
- If a release needs follow-up fixes or documentation polish, make those as
  separate normal commits with descriptive imperative subjects; do not hide
  them inside the `OpenLCR vX.Y.Z` commit.
- Create an annotated `vX.Y.Z` tag whose message starts with
  `OpenLCR vX.Y.Z`, followed by the release summary and exact artifact
  metadata. Tag the verified release commit.
- Avoid rewriting already-published version commits or tags; if history must
  change, coordinate explicitly and force-push only with intent.
