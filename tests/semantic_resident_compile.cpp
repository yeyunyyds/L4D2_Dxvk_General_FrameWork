// Build-only integration check of the actual ResidentFg and custom FG caller.
// No process access or runtime fixture in this translation unit.
#include "frame_generation.h"

#if defined(LDGF_RESIDENT_SOURCE_SHADER)
namespace {
constexpr ldb_camera::SceneCapture validCapture{8,10,11,2,100,101,true,true};
static_assert(validCapture.eligible(8,2,102,10,11,10,1,true));
static_assert(!validCapture.eligible(9,2,102,10,11,10,1,true));
static_assert(!validCapture.eligible(8,3,102,10,11,10,1,true));
static_assert(!validCapture.eligible(8,2,101,10,11,10,1,true));
static_assert(!validCapture.eligible(8,2,102,12,11,10,1,true));
static_assert(!validCapture.eligible(8,2,102,10,12,10,1,true));
static_assert(!validCapture.eligible(8,2,102,10,11,12,1,true));
static_assert(!validCapture.eligible(8,2,102,10,11,10,0,true));
static_assert(!validCapture.eligible(8,2,102,10,11,10,1,false));
constexpr ldb_camera::SceneCapture genericCapture{8,10,11,2,100,101,false,true};
constexpr ldb_camera::SceneCapture lateCapture{8,10,11,2,100,101,true,false};
constexpr ldb_camera::SceneCapture unorderedCapture{8,10,11,2,101,101,true,true};
static_assert(!genericCapture.eligible(8,2,102,10,11,10,1,true));
static_assert(!lateCapture.eligible(8,2,102,10,11,10,1,true));
static_assert(!unorderedCapture.eligible(8,2,102,10,11,10,1,true));
// Never silently truncate the producer's 64-bit ordering value.
constexpr ldb_camera::SceneCapture wideCapture{8,10,11,2,0x100000001ull,0x100000002ull,true,true};
static_assert(wideCapture.eligible(8,2,0x100000003ull,10,11,10,1,true));
static_assert(!wideCapture.eligible(8,2,3,10,11,10,1,true));
constexpr ldb_camera::SceneCapture wrappedCapture{8,10,11,2,0xffffffffull,0,true,true};
static_assert(!wrappedCapture.eligible(8,2,1,10,11,10,1,true));
}
#endif
