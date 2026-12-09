#pragma once
// CI-only stub. Real Bridge uses its own log/log.h.
namespace bridge_util {
struct Logger {static void info(const char*) noexcept {}};
}
