# Hardware verification

Tests ran on one Framework Laptop 13 Pro, Core Ultra X7 358H, Arc B390 PCI 8086:B082, macOS Sequoia 15.8.3 build 24H241 and Darwin 24.6.0. The preserved hardware-tested plugin is XeGfxUserptrTrace 0.6.0, UUID FBC73E09-EF26-32D2-A22E-0EE089A4D277. The renamed XeGfxUserptrFix build awaits its own capture.

## Attempt 184

Eight groups completed 39 imports. Individual sizes were 4, 64, 101, 102, 103, 1024 and 5402 pages. The largest allocation was 22126592 bytes with 22118400 useful bytes and two 4096-byte guards. Its useful size matches a tightly packed 2880x1920 BGRA image. The test used an imported buffer rather than a drawable texture.

A separate group retained 32 small imported buffers and the kernel confirmed 32 active mappings. GPU fills checked through original IOSurface pointers and CPU-written patterns copied by the GPU into separate readbacks passed. The helpers checked 28057600 useful bytes per direction and 319488 guard bytes. All 39 mappings freed 6928 page holds. All 93 logged binds and all stages passed. The manual note was all working.

## Attempt 185

Two independent processes each retained sixteen small imports. Kernel traces attributed sixteen mappings to each PID and confirmed 32 active mappings with interleaved client progress. A third process checked sixteen imports and called _exit(0) while objects remained retained, after GPU completion. All sixteen mappings were freed before a fourth process imported and normally retired four recovery buffers.

All 52 imports passed data/guard checks, with 425984 useful bytes per direction and 425984 guards checked. All 52 mappings freed 208 page holds. Zero-active boundaries followed phases of 32, 16 and 4 mappings. All 138 logged binds and all stages passed. The manual note was all working.

Both captures ended with the core idle, NMXAccel active and installed collection hashes unchanged. Original capture digests and summary records are in provenance/hardware-captures.json. Raw archives remain in the private investigation. Successful raw GPU buffers were not archived, so later analysis checks reports and kernel accounting rather than independently rereading every GPU output.

## Later evidence

[Qualification through Attempt 200](qualification-through-200.md) supersedes the original next-target list below. Shared-surface IPC, budget boundaries and injected allocation-return failure recovery have since passed bounded tests. Clean pending-work teardown remains unresolved after an engine reset.

## Original remaining qualification

These bounded results do not qualify the configured 64 MiB import maximum, every budget ceiling, sustained contention or exhaustive Metal support. Shared-surface IPC, budget exhaustion, allocation-failure recovery and termination with outstanding GPU work remain explicit next targets. Address replacement and full HMM invalidation also remain unresolved. CI fixtures and the renamed build are separate from these observations.
