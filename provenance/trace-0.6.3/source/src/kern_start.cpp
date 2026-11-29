// SPDX-License-Identifier: BSD-2-Clause
#include <Headers/plugin_start.hpp>
#include <Headers/kern_api.hpp>
extern void startXeUserptrTrace();
static const char *off[] {"-xeuserptroff"};
static const char *dbg[] {"-xeuserptrdbg"};
PluginConfiguration ADDPR(config) {
    xStringify(PRODUCT_NAME), parseModuleVersion(xStringify(MODULE_VERSION)),
    LiluAPI::AllowNormal | LiluAPI::AllowInstallerRecovery | LiluAPI::AllowSafeMode,
    off, arrsize(off), dbg, arrsize(dbg), nullptr, 0,
    KernelVersion::Sequoia, KernelVersion::Sequoia, []() { startXeUserptrTrace(); }
};
