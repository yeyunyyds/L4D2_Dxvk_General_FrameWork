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
}
#endif
