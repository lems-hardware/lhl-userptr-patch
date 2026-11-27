// SPDX-License-Identifier: BSD-2-Clause
#include <Headers/plugin_start.hpp>
#include <Headers/kern_api.hpp>
extern void startXeUserptrFixTrace();
static const char *off[] {"-xeuserptrfixoff"};
static const char *dbg[] {"-xeuserptrfixdbg"};
PluginConfiguration ADDPR(config) {
    xStringify(PRODUCT_NAME), parseModuleVersion(xStringify(MODULE_VERSION)),
    LiluAPI::AllowNormal | LiluAPI::AllowInstallerRecovery | LiluAPI::AllowSafeMode,
    off, arrsize(off), dbg, arrsize(dbg), nullptr, 0,
    KernelVersion::Sequoia, KernelVersion::Sequoia, []() { startXeUserptrFixTrace(); }
};
