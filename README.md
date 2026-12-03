## lhl-userptr-patch

This repository contains my standalone **XeGfxUserptrTrace** Lilu plugin for the Framework Laptop 13 Pro graphics investigation. It implements the missing wired userptr population and cleanup path in one explicitly identified XeGfx 0.0.47 executable.

The current developer preview is **0.6.3**, retaining its hardware-tested **XeGfxUserptrTrace** identity. It includes native-task ownership accounting, dynamic mapping storage, admission budgets and a default-off allocation-failure diagnostic. Attempt 197 verified the current build's failure unwind and retry paths. Clean pending-work retirement remains unresolved after an engine reset in Attempt 198.

| Component | Tested configuration |
| --- | --- |
| Laptop | Framework Laptop 13 Pro, Intel Core Ultra X7 358H |
| Graphics | Intel Arc B390, Panther Lake Xe3, PCI 8086:B082 |
| System | macOS Sequoia 15.8.3, build 24H241, Darwin 24.6.0, x86_64 |
| Bootloader | OpenCore DEBUG 1.0.8 |
| Plugin | XeGfxUserptrTrace 0.6.3, org.lems-hardware.XeGfxUserptrTrace |
| Dependencies | Lilu and the exact supported XeGfx core |

## Current Progress

| Component | Status | Notes |
| --- | --- | --- |
| Large import | Verified in bounded tests | Attempt 184 passed a 22126592-byte import with 22118400 useful bytes and two page guards. |
| Mapping capacity | Verified in bounded tests | Kernel traces confirmed 32 active mappings in one process, then across two independent clients. |
| Shared surfaces and retirement | Verified after completed GPU work | Shared IOSurface producer/consumer checks and broker retirement passed in Attempt 189. |
| Ownership and budgets | Verified in bounded tests | Native-task accounting corrected cross-process quota aliasing. Per-owner and global byte/record refusal, reuse and recovery passed. |
| Allocation-failure recovery | Verified with the current build | Attempt 197 passed four construction-site failure returns, zero-resource unwind and identical retries. |
| Pending-work process exit | Recovery observed, clean teardown unqualified | Attempt 198 retired accounting and recovered a later GPU store, but produced an engine reset and timeout diagnostics. |
| Invalidation and sustained concurrency | Open work | General HMM invalidation, address replacement, physical memory pressure and sustained lock contention remain unqualified. |

These results span the implementation's qualification history across revisions. The exact current bundle comes from Attempt 197 and was also exercised in Attempt 198. The [qualification record](docs/qualification-through-200.md) preserves the individual tests and limits.

## What It Fixes

The selected core's xe_hmm_userptr_populate_range returns unsupported, while its userptr unmap and SG-free helpers are stubs. The plugin supplies an owner-checked wired-page mapping, DMA setup and lifetime cleanup. It retains the original VM-bind call and installs cleanup hooks before enabling population.

Each import owns a dynamically allocated page vector and flat scatter/gather table with matching allocations and frees. A global sleeping lock protects registry operations. Ownership uses retained native-task identity, correcting the earlier compatibility-task alias. Pages remain held through DMA unmap until final VMA retirement. Changed notifier sequences are refused, while safe private-backing retirement with GPU work pending remains unqualified.

Admission limits are 64 MiB per import, 128 MiB per owner and 256 MiB globally, with 64 records per owner and 256 globally. Bounded hardware tests exercised these ceilings with refusal, release and recovery checks. Wired-page lifetime and sequence refusal do not implement full Linux HMM invalidation.

See the [current qualification](docs/qualification-through-200.md) and broader [platform investigation](https://github.com/lems-hardware/lhl-hackintosh-docs). Earlier findings remain in the [documentation archive](docs/).

## Developer Preview

Download [XeGfxUserptrTrace-0.6.3-tested.zip](provenance/trace-0.6.3/XeGfxUserptrTrace-0.6.3-tested.zip) or browse the [exact tested bundle](provenance/trace-0.6.3/XeGfxUserptrTrace.kext). Its identifier, UUID and executable digest are recorded in [the current identity record](provenance/trace-0.6.3/identity.json). Verify with [SHA256SUMS](SHA256SUMS).

```sh
python3 tools/verify-package.py
python3 check-core.py /path/to/XeGfx.kext/Contents/MacOS/XeGfx
```

For an existing supported experimental setup, preserve a working EFI. Use XeGfxUserptrTrace.kext from the current download and the Kernel/Add values below. Keep one implementation enabled. Place it after Lilu and before XeGfx, preserving other required plugin ordering.

| OpenCore field | Preview value |
| --- | --- |
| Arch | x86_64 |
| BundlePath | XeGfxUserptrTrace.kext |
| ExecutablePath | Contents/MacOS/XeGfxUserptrTrace |
| PlistPath | Contents/Info.plist |
| MinKernel / MaxKernel | 24.6.0 / 24.6.0 |

No enabling argument is required. `-xeuserptroff` disables this build and `-xeuserptrdbg` enables Lilu debug logging. Validate the complete EFI with its matching validator, then boot fresh. Confirm the hook marker before qualification:

```sh
sudo dmesg | grep -F 'USERPTR_MAPPING_INSTALLED version=0.6.3 original_bind_preserved=1 dynamic_storage=1 flat_sg=1 budgets=1'
```

Also check the loaded identifier and UUID against [the current identity record](provenance/trace-0.6.3/identity.json). The allocation-failure control remains off unless deliberately armed for a diagnostic. Preserve profile and signature refusals. Metal discovery, display takeover and WindowServer integration require their own work.

## Source and Verification

The [matching source archive](provenance/trace-0.6.3/XeGfxUserptrTrace-0.6.3-source.zip) and [source tree](provenance/trace-0.6.3/source/) are included with the tested binary. The builder requires the original Investigation directory layout and pinned external SDK, Lilu and toolchain, so it is not presented as a self-contained rebuild recipe. Original identities and historical packages remain under [provenance](provenance/).

GitHub Actions verifies file/archive integrity, the exact current artifact and retained historical provenance, plus host SG, resource-lifecycle, budget and profile fixtures. CI does not boot macOS or qualify a new kext on hardware.

## License

Local source uses [BSD-2-Clause](LICENSE), with its [original notice](licenses/LOCAL-SOURCE.txt) preserved. Lilu startup code retains [BSD-3-Clause](licenses/LILU.txt), and linked MacKernelSDK startup code retains [APSL-2.0](licenses/APSL-2.0.txt). Corresponding startup sources are included. See [third-party notices](THIRD-PARTY.md).

## Credits

- [Acidanthera / Lilu](https://github.com/acidanthera/Lilu) and [MacKernelSDK](https://github.com/acidanthera/MacKernelSDK) for patching APIs, bootstrap and kernel build resources.
- [watchthelight / WTLIntelGfx](https://github.com/watchthelight-labs/WTLIntelGfx), [InSnh-Gd's pinned Panther Lake fork](https://github.com/InSnh-Gd/WTLIntelGfx/tree/5ffc79fb9e53eb820899edd644b83681bea3aa39), Linux DRM/xe, Intel and FreeBSD LinuxKPI/drm-kmod contributors for the driver and memory infrastructure.
- [Mubai's experimental userptr work](https://github.com/yangyishuo1124/Mubai-s-Hackintosh-Logs/tree/f7164ac366a74dfcc641c2098c9908affd26a462) for the dynamic-import ownership comparison. This exact-core shim uses its own integration.
- LLVM/Clang and [cctools-port](https://github.com/tpoechtrager/cctools-port) for Linux cross-build tools.

The Framework workloads also use the private graphics stack credited in the platform documentation, including NullMoth, MeowXE3-packaged components, Mesa/ANV, libdrm and Khronos. Those components are outside this package.
