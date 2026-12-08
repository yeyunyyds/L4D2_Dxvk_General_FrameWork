// SPDX-License-Identifier: MIT
#pragma once
#include "fsr_backend_api.h"
#include "ldgf_fsr_trial_gate.h"

// Optional ABI. Not exported in normal FSR builds: define
// LDGF_FSR_TRIAL_ENABLED only for isolated research builds.
// The existing LdbFsrGetInterface is not changed.
namespace ldgf_fsr_trial {
struct Api {
  uint32_t version = Version;
  uint32_t size = sizeof(Api);
  // Borrowed legacy FSR context returned by LdbFsrApi::create.
  // The caller owns cmd recording and GPU submission/retirement.
  int (*dispatch)(void *, VkCommandBuffer, const LdbFsrFrame *,
                  const Frame *, char *, size_t) = nullptr;
  void (*reset)(void *) = nullptr;
};
}
