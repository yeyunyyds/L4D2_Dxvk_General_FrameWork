// SPDX-License-Identifier: MIT
#pragma once
#include <cstdio>
#include <share.h>

namespace ldgf_live_log {
// Allow concurrent readers but not another writer; callers own the FILE.
inline FILE* open(const wchar_t* path) noexcept {
 return _wfsopen(path,L"w",_SH_DENYWR);
}
}
