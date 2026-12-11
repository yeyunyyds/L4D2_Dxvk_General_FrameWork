// SPDX-License-Identifier: MIT
#include "../tools/host_extension/fsr_f7_sparse_reproject.h"
// Keep the C++ assertions active in CI Release builds.
#ifdef NDEBUG
#undef NDEBUG
#endif
#include <cassert>
using namespace ldgf_f7_sparse;
static Matrix identity(){
 Matrix m{};
 m[0]=m[5]=m[10]=m[15]=1.f;
 return m;
}
int main(){
 Frame a{};a.valid=true;a.width=1920;a.height=1200;
 a.words.fill(ldgf_f7_pixels::Mask);
 // Every tile is filled with a different non-clear depth for robust mapping.
 for(unsigned tile=0;tile<ldgf_f7_pixels::Tiles;++tile)
  for(unsigned p=0;p<ldgf_f7_pixels::PixelsPerTile;++p)
   a.words[tile*ldgf_f7_pixels::PixelsPerTile+p]=
    ldgf_f7_pixels::Mask/3u+tile*100u;
 const Matrix m=identity();
 auto z=assess(a,m,a,m);
 assert(z.invertible&&z.comparable&&z.coverageSufficient);
 assert(z.nonClearCurrent==ldgf_f7_pixels::Samples);
 assert(z.overlap==ldgf_f7_pixels::Samples&&z.agree==z.overlap);
 assert(z.disagree==0&&z.coveredTiles==ldgf_f7_pixels::Tiles);
 assert(z.rigidMotionCandidate&&z.motionMatches==z.overlap);
 assert(std::abs(z.meanMotionXPixels)<1e-9&&
        std::abs(z.meanMotionYPixels)<1e-9);
 Frame different=a;
 different.words.fill(ldgf_f7_pixels::Mask/2u);
 z=assess(a,m,different,m);
 assert(z.comparable&&z.coverageSufficient&&z.agree==0);
 assert(z.disagree==ldgf_f7_pixels::Samples);
 assert(!z.rigidMotionCandidate&&z.motionMatches==0);
 // A subpixel camera offset must still leave overlap but not
 // incorrectly validate depth from unrelated samples.
 Matrix slight=m;slight[3]=0.001f;
 z=assess(a,m,a,slight);
 assert(z.comparable&&z.projectedInside>0&&z.overlap>0);
 assert(z.motionMatches>0&&z.rigidMotionCandidate);
 assert(z.meanMotionXPixels<0&&z.meanMotionXPixels>-2.0);
 assert(z.maxMotionPixels>0);
 Matrix displaced=m;displaced[3]=0.2f;
 z=assess(a,m,a,displaced);
 assert(z.comparable&&!z.coverageSufficient);
 Matrix singular{};
 assert(!assess(a,m,a,singular).invertible);
 Frame invalid=a;invalid.valid=false;
 assert(!assess(invalid,m,a,m).comparable);
 invalid=a;invalid.width=1200;
 assert(!assess(invalid,m,a,m).comparable);
 assert(patchIndex(1920,1200,1,1)==-1);
 assert(patchIndex(1920,1200,
     int(ldgf_f7_pixels::offset(1920,0)),int(ldgf_f7_pixels::offset(1200,0)))==0);
}
