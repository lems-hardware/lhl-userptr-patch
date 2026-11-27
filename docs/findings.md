# Wired userptr findings

The exact core has an unsupported HMM population stub and empty userptr unmap/free helpers. The local plugin replaces those paths while preserving the original VM-bind invocation. It checks the loaded core's UUID/header, symbol VM offsets, function signatures and structure access instructions before installing routes. Cleanup routes are installed first.

Initial population requires the VMA's notifier owner to match the current LinuxKPI address space and rejects kernel-task population. Range, alignment, existing SG state and notifier sequence are checked. The page hold and SG/DMA helpers retain their exact deployed-core calling conventions. Only the verified SG pointer and sequence fields are published.

The registry owns dynamic records and page vectors. Each flat SG entry describes one wired page. Table and entry storage use matching IOMalloc/IOFree calls rather than entering the old core allocator's page/chaining branches. This trades simpler ownership for potentially more per-page DMA setup work. Throughput and contention need measurement.

DMA unmap retains wired pages and the mapping record. Final VMA retirement clears publication, unmaps DMA, releases table storage, unwires pages and removes the charged record. The exact core's late cleanup path supplies the GPU-fence lifetime boundary. This is specific to the pinned executable.

One global sleeping lock protects allocation, publication, reuse and cleanup. Existing mappings can be reused by workers after owner/range/state checks. An unexpected sequence change is refused while preserving live ownership. Neither worker reuse nor wiring implements foreign-pointer permission, shared-surface IPC or normal Linux HMM invalidation callbacks.

The global and per-owner budgets account for retained records until final retirement. Host tests exercise admission limits and construction failures. Hardware captures cover a desktop-sized imported buffer, 32 active mappings, independent clients and process exit after GPU completion. Budget exhaustion, allocation-failure recovery on hardware, pending-GPU termination, address replacement and full invalidation remain priorities.

The runtime guards qualify binary compatibility. They are not a cryptographic trust boundary. The offline check additionally requires the exact file SHA-256. Other builds reporting version 0.0.47 must be rejected unless independently reviewed.
