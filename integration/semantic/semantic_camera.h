#pragma once
// Provider-independent camera validation. No Bridge or graphics API headers.
#include <array>
#include <cmath>
#include <utility>
#include <cstddef>
namespace ldgf::semantic {
using Matrix = std::array<float,16>;
inline bool invertible(const Matrix& m) noexcept {
  double a[4][4]{};
  for (std::size_t r=0;r<4;++r) {
    double scale=0;
    for (std::size_t c=0;c<4;++c) {
      const double v=m[r*4+c];
      if (!std::isfinite(v)) return false;
      a[r][c]=v;
      if (std::abs(v)>scale) scale=std::abs(v);
    }
    if (scale==0) return false;
    for (std::size_t c=0;c<4;++c) a[r][c]/=scale;
  }
  for (std::size_t c=0;c<4;++c) {
    std::size_t pivot=c;
    for (std::size_t r=c+1;r<4;++r)
      if (std::abs(a[r][c])>std::abs(a[pivot][c])) pivot=r;
    if (std::abs(a[pivot][c])<1e-12) return false;
    if (pivot!=c) for (std::size_t k=c;k<4;++k) std::swap(a[c][k],a[pivot][k]);
    for (std::size_t r=c+1;r<4;++r) {
      const double factor=a[r][c]/a[c][c];
      for (std::size_t k=c+1;k<4;++k) a[r][k]-=factor*a[c][k];
      a[r][c]=0;
    }
  }
  return true;
}
}
