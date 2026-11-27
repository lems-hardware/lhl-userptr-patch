# Build and verification

The renamed build targets the same exact XeGfx core as the tested Trace-named implementation. Its identifier and UUID differ. A successful build does not transfer the original hardware qualification to this new artifact.

Supply external MacKernelSDK, Lilu developer resources, a Darwin x86_64-capable Clang C++ compiler and kext-capable ld64. The local build used Clang 23.1.4 and ld64-711 on Linux. The selected input hashes and normalized commands are in provenance/build.json. They are not a complete transitive dependency lock.

```sh
python3 build.py --sdk /path/to/MacKernelSDK --lilu /path/to/Lilu.kext/Contents/Resources --clang /path/to/clang++ --ld /path/to/ld64
python3 tests/run.py
python3 tools/verify-package.py
```

Output goes to build/XeGfxUserptrFix.kext with logs, commands and selected input hashes under build/. Set any Linux toolchain shared-library search path in the calling environment. Published kexts/ files are untouched by builds. Host tests need Python 3 and a C++14 compiler.

The original low Mach-O deployment target is retained for kext construction. Actual evidence is on Darwin 24.6.0 and the supplied OpenCore entry restricts loading to that version.

The rename changes product names, bundle metadata, start-symbol names, diagnostic prefixes and the off/debug boot arguments. The mapping algorithm, limits, lock, core profile and ABI guards are preserved. tools/verify-package.py checks those exact transformations against the retained original source.

The build tree is excluded from publication. The corresponding startup source and notices accompany linked third-party code. Rebuilding can change binary identity even with identical source, so inspect the resulting UUID and retain a separate hardware record.
