// SPDX-License-Identifier: BSD-2-Clause
#pragma once
// Development admission limits, not hardware-qualified capacities.
namespace ImportPolicy {
constexpr unsigned long long maxImportBytes=64ULL*1024*1024;
constexpr unsigned long long maxOwnerBytes=128ULL*1024*1024;
constexpr unsigned long long maxGlobalBytes=256ULL*1024*1024;
constexpr unsigned maxOwnerRecords=64, maxGlobalRecords=256;
}
