// Compile and execute the isolated Windows Bridge semantic Host capture path
// against actual Windows SDK D3D9 declarations, with a minimal logger stub.
#include <windows.h>
#include <d3d9.h>
namespace bridge_util {
struct Logger {static void info(const char*) noexcept {}};
}
#include "../../integration/semantic/semantic_host.h"
int main(){
 using namespace ldgf::semantic;
 SurfaceWitness invalid{};
 if(invalid.valid())return 1;
 CapturedPhases p{};
 if(p.candidate())return 2;
 if(!ldgf::semantic::host::states().empty())return 3;
 return 0;
}
