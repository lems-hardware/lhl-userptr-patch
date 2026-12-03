## lhl-userptr-patch

This repository contains my **XeGfxUserptrTrace 0.6.3** Lilu plugin for the Framework Laptop 13 Pro graphics investigation. It supplies the missing wired userptr population and cleanup path in one explicitly identified XeGfx executable. The published bundle retains its exact hardware-tested name, identifier and UUID.

The current build includes native-task ownership accounting, dynamic mapping storage, byte/record budgets and a default-off allocation-failure diagnostic. Bounded hardware tests cover shared surfaces, quota refusal/recovery and allocation-failure unwind. **Clean pending-work retirement remains unresolved:** Attempt 198 required an engine reset after process termination.

## Contents

- [Current qualification](#current-qualification)
- [Download and identity](#download-and-identity)
- [Supported configuration](#supported-configuration)
- [Installation and verification](#installation-and-verification)
- [Mapping and lifetime model](#mapping-and-lifetime-model)
- [Source and documentation](#source-and-documentation)
- [License](#license)
- [Credits](#credits)

## Current Qualification

| Area | Confirmed evidence | Boundary |
| --- | --- | --- |
| Shared surfaces | Producer/consumer IOSurface imports and surviving-consumer checks passed, with broker retirement in Attempt 189. | GPU work completed before producer exit. |
| Ownership | Retained native-task identities corrected cross-process quota aliasing. | General address replacement and HMM invalidation remain unqualified. |
| Admission budgets | Per-import, per-owner and global byte/record refusal, reuse and recovery passed bounded tests. | Not sustained contention or physical memory pressure. |
| Failure unwind | Attempt 197 exercised allocation-return failures at four construction sites, zero-resource unwind and successful retries using the current build. | One-page diagnostic cases. |
| Pending-work process exit | Accounting retired and a later GPU store recovered in Attempt 198. | Engine reset and timeout diagnostics prevent a clean teardown qualification. |
| Desktop integration | Later application rendering results are recorded in the platform investigation. | No accelerated WindowServer qualification or general application compatibility claim. |

Earlier rows describe the implementation's qualification history across revisions. The exact current artifact comes from Attempt 197 and was also exercised in Attempt 198. See [qualification through Attempt 200](docs/qualification-through-200.md) for the individual controls, failed runs and limits. Later compositor findings belong to the [platform graphics evidence](https://github.com/lems-hardware/lhl-hackintosh-docs/blob/main/logs/graphics-evidence.md), rather than being attributed to userptr alone.

## Download and Identity

- [Hardware-tested bundle ZIP](provenance/trace-0.6.3/XeGfxUserptrTrace-0.6.3-tested.zip)
- [Exact bundle](provenance/trace-0.6.3/XeGfxUserptrTrace.kext)
- [Matching source ZIP](provenance/trace-0.6.3/XeGfxUserptrTrace-0.6.3-source.zip) and [source tree](provenance/trace-0.6.3/source/)
- [Identity record](provenance/trace-0.6.3/identity.json) and [SHA256SUMS](SHA256SUMS)

| Field | Current artifact |
| --- | --- |
| Product | XeGfxUserptrTrace 0.6.3 |
| Bundle identifier | org.lems-hardware.XeGfxUserptrTrace |
| Mach-O UUID | B49E767B-6527-3C40-B12C-035863E26F8B |
| Executable SHA-256 | 459565b4733105a084975e53bdde85aff715904fdddbf1b4f28450b334d4ef4a |

## Supported Configuration

| Component | Tested configuration |
| --- | --- |
| Laptop | Framework Laptop 13 Pro, Intel Core Ultra X7 358H |
| Graphics | Intel Arc B390, Panther Lake Xe3, PCI 8086:B082 |
| System | macOS Sequoia 15.8.3, build 24H241, Darwin 24.6.0, x86_64 |
| Bootloader | OpenCore DEBUG 1.0.8 |
| Dependencies | Lilu and the exact supported XeGfx core |
| Supported core UUID | 711C3CE5-C9AE-5311-AFFC-4E6AE247F529 |
| Supported core SHA-256 | 281e42700bf1321793856798d243f101c43daf95ade762255e025ffd8ede4f79 |

The core reports version 0.0.47. Matching a version string alone is insufficient. Preserve the UUID, byte signatures and ABI checks in the published source.

## Installation and Verification

For an existing supported experimental setup, preserve a working EFI. Use the bundle linked above and keep only one userptr implementation enabled. Place it after Lilu and before XeGfx, preserving the ordering of other required plugins.

| OpenCore field | Value |
| --- | --- |
| Arch | x86_64 |
| BundlePath | XeGfxUserptrTrace.kext |
| ExecutablePath | Contents/MacOS/XeGfxUserptrTrace |
| PlistPath | Contents/Info.plist |
| MinKernel / MaxKernel | 24.6.0 / 24.6.0 |

Validate the complete EFI with its matching validator and boot fresh. No enabling argument is required. `-xeuserptroff` disables this build and `-xeuserptrdbg` enables Lilu debug logging. Verify the loaded identity against the record above and check the mapping hook marker:

```sh
sudo dmesg | grep -F 'USERPTR_MAPPING_INSTALLED version=0.6.3'
```

The full marker also reports original-bind preservation, dynamic storage, flat SG tables, budgets, native accounting, retained task references and allocation-failure support. A hook marker establishes installation of the route, not workload completion. Do not ignore a profile or signature refusal. Fault injection remains off unless deliberately armed for a diagnostic.

## Mapping and Lifetime Model

The selected core's xe_hmm_userptr_populate_range returns unsupported, while its userptr unmap and SG-free helpers are stubs. The plugin supplies owner-checked wired pages, DMA setup and cleanup, while preserving the original VM-bind call. Cleanup hooks are installed before population is enabled.

Each import owns a dynamically allocated page vector and flat scatter/gather table with matching allocation/free paths. A global sleeping lock protects the registry. Ownership uses retained native-task identity, rather than the compatibility-task representation that aliased independent processes. Changed notifier sequences are refused. Wired-page lifetime and sequence refusal do not implement full Linux HMM invalidation.

Admission limits are 64 MiB per import, 128 MiB per owner and 256 MiB globally, with 64 records per owner and 256 globally. These ceilings passed bounded refusal/reuse tests across the implementation's history. General invalidation, address replacement, sustained lock contention, physical-memory-pressure failures and clean pending-work backing retirement remain open.

## Source and Documentation

The [current source](provenance/trace-0.6.3/source/) includes the exact investigation builder. It requires the original Investigation directory layout and pinned external SDK, Lilu and toolchain. It is not presented as a self-contained rebuild recipe. The [identity record](provenance/trace-0.6.3/identity.json) records that boundary.

Run repository integrity checks with:

```sh
python3 tools/verify-package.py
python3 tests/run.py
```

The verifier checks the current artifact's version, executable digest, Mach-O UUID and source/binary archives, alongside retained historical package provenance. GitHub Actions also exercises host SG, resource-lifecycle, budget and profile fixtures. Host tests do not boot macOS or qualify new hardware behavior.

Historical package, rename and early qualification records remain under [provenance](provenance/) and [docs](docs/). The [main platform investigation](https://github.com/lems-hardware/lhl-hackintosh-docs) records the ongoing Metal and display work.

## License

Local source uses [BSD-2-Clause](LICENSE), with its [original notice](licenses/LOCAL-SOURCE.txt) preserved. Lilu startup code retains [BSD-3-Clause](licenses/LILU.txt), and linked MacKernelSDK startup code retains [APSL-2.0](licenses/APSL-2.0.txt). Corresponding startup sources are included. See [third-party notices](THIRD-PARTY.md).

## Credits

- [Acidanthera / Lilu](https://github.com/acidanthera/Lilu) and [MacKernelSDK](https://github.com/acidanthera/MacKernelSDK) for patching APIs, bootstrap and kernel build resources.
- [watchthelight / WTLIntelGfx](https://github.com/watchthelight-labs/WTLIntelGfx), [InSnh-Gd's pinned Panther Lake fork](https://github.com/InSnh-Gd/WTLIntelGfx/tree/5ffc79fb9e53eb820899edd644b83681bea3aa39), Linux DRM/xe, Intel and FreeBSD LinuxKPI/drm-kmod contributors for the driver and memory infrastructure.
- [Mubai's experimental userptr work](https://github.com/yangyishuo1124/Mubai-s-Hackintosh-Logs/tree/f7164ac366a74dfcc641c2098c9908affd26a462) for the dynamic-import ownership comparison. This exact-core shim uses its own integration.
- LLVM/Clang and [cctools-port](https://github.com/tpoechtrager/cctools-port) for Linux cross-build tools.

The Framework workloads also use the private graphics stack credited in the platform documentation, including NullMoth, MeowXE3-packaged components, Mesa/ANV, libdrm and Khronos. Those components are outside this package.
