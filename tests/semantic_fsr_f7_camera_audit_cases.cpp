// SPDX-License-Identifier: MIT
#include "../tools/host_extension/fsr_f7_camera_audit.h"
#include <cassert>
#include <limits>
using namespace ldgf_f7_camera;
static Matrix identity4(){
 Matrix m{};
 m[0]=m[5]=m[10]=m[15]=1.f;return m;
}
int main(){
 Observation o{};
 auto q=evaluate(o);
 assert(!q.fixedFunctionCandidate&&!q.viewFinite);
 o.view=identity4();o.projection=identity4();
 o.viewRead=o.projectionRead=true;
 q=evaluate(o);
 assert(q.viewFinite&&q.projectionFinite);
 assert(q.viewIdentity&&q.projectionIdentity);
 assert(!q.projectionPerspectiveCandidate&&!q.fixedFunctionCandidate);
 o.projection=Matrix{};
 o.projection[0]=1.25f;o.projection[5]=2.0f;
 o.projection[10]=1.0001f;o.projection[11]=1.f;
 o.projection[14]=-0.1f;
 q=evaluate(o);
 assert(q.projectionPerspectiveCandidate&&q.viewAffineCandidate);
 assert(q.fixedFunctionCandidate);
 auto prev=o;
 auto d=compare(prev,o);
 assert(d.comparable&&!d.viewChanged&&!d.projectionChanged);
 o.view[12]=0.25f;
 d=compare(prev,o);
 assert(d.viewChanged&&!d.projectionChanged);
 assert(d.viewMaxAbsolute==0.25f);
 o.projection[0]=1.3f;
 d=compare(prev,o);
 assert(d.viewChanged&&d.projectionChanged);
 assert(d.projectionMaxAbsolute>0.04f);
 assert(hash(o.view)!=hash(prev.view));
 o.view[3]=0.2f; // not a normal affine D3D view.
 assert(!evaluate(o).viewAffineCandidate);
 o.view[0]=std::numeric_limits<float>::quiet_NaN();
 assert(!evaluate(o).viewFinite&&!compare(prev,o).comparable);
 o.viewRead=false;
 assert(!evaluate(o).viewFinite);
}
