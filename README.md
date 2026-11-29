## lhl-userptr-patch

This repository contains my standalone **XeGfxUserptrFix** Lilu plugin for the Framework Laptop 13 Pro graphics investigation. It implements the missing wired userptr population and cleanup path in one explicitly identified XeGfx 0.0.47 executable.

The developer preview is **0.6.0**. Its memory implementation passed **Attempts 184 and 185** under the original name **XeGfxUserptrTrace**. The renamed build passes local build and host checks and awaits its own hardware capture. Both identities and the original tested artifact are preserved.

| Component | Tested configuration |
| --- | --- |
| Laptop | Framework Laptop 13 Pro, Intel Core Ultra X7 358H |
| Graphics | Intel Arc B390, Panther Lake Xe3, PCI 8086:B082 |
| System | macOS Sequoia 15.8.3, build 24H241, Darwin 24.6.0, x86_64 |
| Bootloader | OpenCore DEBUG 1.0.8 |
| Plugin | XeGfxUserptrFix 0.6.0, org.lems-hardware.XeGfxUserptrFix |
| Dependencies | Lilu and the exact supported XeGfx core |

## Later hardware results

The tested Trace implementation reached **0.6.3**. [Source, exact tested bundle and archives](provenance/trace-0.6.3/) are preserved with its original identity. [Qualification through Attempt 200](docs/qualification-through-200.md) covers shared-surface IPC, native-task quota correction, budget exhaustion and allocation-failure recovery. Pending-work termination caused an engine reset in Attempt 198, and the separate WindowServer trial ended in a watchdog panic in Attempt 200. Clean pending-work retirement and accelerated compositing remain unqualified. The Fix 0.6.0 preview below is unchanged.

## Original preview qualification

| Component | Status | Notes |
| --- | --- | --- |
| Large import | Verified with the original name | Attempt 184 passed a 22126592-byte import with 22118400 useful bytes and two page guards. |
| Mapping capacity | Verified in bounded tests | Kernel traces confirmed 32 active mappings in one process, then across two independent clients. |
| Data and retirement | Verified in recorded workloads | GPU fills, CPU-to-GPU readback and guards passed. All 39 mappings in 184 and 52 mappings in 185 were freed. |
| Process-exit cleanup | Verified after completed GPU work | A client exited with sixteen live imports. All were freed before a recovery client imported four more. |
| Renamed build | Built and host-checked | XeGfxUserptrFix has a new identifier and binary UUID. Its own hardware capture is pending. |
| Invalidation and shared-surface IPC | Open work | General HMM invalidation, address replacement and sharing one surface between processes remain unqualified. |
| Budgets and concurrency | Partially qualified | Hardware quota exhaustion, allocation-failure recovery and sustained contention remain open. |

## What It Fixes

The selected core's xe_hmm_userptr_populate_range returns unsupported, while its userptr unmap and SG-free helpers are stubs. The plugin supplies an owner-checked wired-page mapping, DMA setup and lifetime cleanup. It retains the original VM-bind call and installs cleanup hooks before enabling population.

Each import owns a page vector and flat scatter/gather table with matching allocations and frees. A global sleeping lock protects registry operations. Pages remain held through DMA unmap until final VMA retirement. Changed notifier sequences are refused.

Admission limits are 64 MiB per import, 128 MiB per owner and 256 MiB globally, with 64 records per owner and 256 globally. These are policy ceilings. Hardware captures do not reach every ceiling. Wired-page lifetime and sequence refusal do not implement full Linux HMM invalidation.

For later results, see [qualification through 200](docs/qualification-through-200.md). The following original-preview findings describe Attempts 184-185.

See the [technical findings](docs/findings.md), [hardware verification](docs/hardware-verification.md) and broader [platform investigation](https://github.com/lems-hardware/lhl-hackintosh-docs).

## Developer Preview

Download [XeGfxUserptrFix-0.6.0-preview.zip](kexts/XeGfxUserptrFix-0.6.0-preview.zip) or browse the [renamed bundle](kexts/XeGfxUserptrFix.kext). The exact tested predecessor is in [XeGfxUserptrTrace-0.6.0-attempt-184.zip](provenance/XeGfxUserptrTrace-0.6.0-attempt-184.zip). Verify with [SHA256SUMS](SHA256SUMS).

```sh
python3 tools/verify-package.py
python3 check-core.py /path/to/XeGfx.kext/Contents/MacOS/XeGfx
```

For an existing supported experimental setup, preserve a working EFI. Replace the old Trace bundle and its Kernel/Add entry with XeGfxUserptrFix.kext and the entry in [OpenCore-Add.plist](OpenCore-Add.plist). Keep one implementation enabled. Place it after Lilu and before XeGfx, preserving other required plugin ordering.

| OpenCore field | Preview value |
| --- | --- |
| Arch | x86_64 |
| BundlePath | XeGfxUserptrFix.kext |
| ExecutablePath | Contents/MacOS/XeGfxUserptrFix |
| PlistPath | Contents/Info.plist |
| MinKernel / MaxKernel | 24.6.0 / 24.6.0 |

No enabling argument is required. `-xeuserptrfixoff` disables the renamed plugin and `-xeuserptrfixdbg` enables Lilu debug logging. Validate the complete EFI with its matching validator, then boot fresh. Confirm the hook marker before qualification:

```sh
sudo dmesg | grep -F 'USERPTR_MAPPING_INSTALLED version=0.6.0 original_bind_preserved=1 dynamic_storage=1 flat_sg=1 budgets=1'
```

Also check the loaded identifier and UUID against [build provenance](provenance/build.json), since the old name prints the same workload marker. Preserve profile and signature refusals. Metal discovery, display takeover and WindowServer integration require their own work.

## Source and Verification

The [source archive](source/XeGfxUserptrFix-0.6.0-source.zip), [build instructions](docs/build.md), [supported profile](profiles.json) and [rename comparison](provenance/rename.json) are included. Original tested kernel source and binary are preserved under provenance. Functional mapping source is unchanged by the documented name substitutions.

GitHub Actions verifies file and archive integrity, rename provenance and host SG, resource-lifecycle, budget and profile fixtures. CI does not boot macOS or qualify a new kext on hardware.

## License

Local source uses [BSD-2-Clause](LICENSE), with its [original notice](licenses/LOCAL-SOURCE.txt) preserved. Lilu startup code retains [BSD-3-Clause](licenses/LILU.txt), and linked MacKernelSDK startup code retains [APSL-2.0](licenses/APSL-2.0.txt). Corresponding startup sources are included. See [third-party notices](THIRD-PARTY.md).

## Credits

- [Acidanthera / Lilu](https://github.com/acidanthera/Lilu) and [MacKernelSDK](https://github.com/acidanthera/MacKernelSDK) for patching APIs, bootstrap and kernel build resources.
- [watchthelight / WTLIntelGfx](https://github.com/watchthelight-labs/WTLIntelGfx), [InSnh-Gd's pinned Panther Lake fork](https://github.com/InSnh-Gd/WTLIntelGfx/tree/5ffc79fb9e53eb820899edd644b83681bea3aa39), Linux DRM/xe, Intel and FreeBSD LinuxKPI/drm-kmod contributors for the driver and memory infrastructure.
- [Mubai's experimental userptr work](https://github.com/yangyishuo1124/Mubai-s-Hackintosh-Logs/tree/f7164ac366a74dfcc641c2098c9908affd26a462) for the dynamic-import ownership comparison. This exact-core shim uses its own integration.
- LLVM/Clang and [cctools-port](https://github.com/tpoechtrager/cctools-port) for Linux cross-build tools.

The Framework workloads also use the private graphics stack credited in the platform documentation, including NullMoth, MeowXE3-packaged components, Mesa/ANV, libdrm and Khronos. Those components are outside this package.
