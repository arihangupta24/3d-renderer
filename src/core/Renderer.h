#pragma once
#include <cstdint>
#include <vector>

#include "core/Math.h"
#include "core/ObjLoader.h"

class Renderer
{
public:
  Renderer(int width, int height) : W(width), H(height)
  {
    reserveInternal(0);
  }
  void resize(int width, int height)
  {
    W = width;
    H = height;
  }

  struct Line2f
  {
    Vec2f a, b;
  };

  // Unoptimized: render ALL edges (only mathematically required clipping)
  std::vector<Line2f>
  buildProjectedLines(const Mat4& V, const Mat4& P, const Mesh& mesh, float znear);

  // Optimized variant: allows cheap screen-space LOD and a soft cap.
  std::vector<Line2f> buildProjectedLinesOpt(const Mat4& V,
                                             const Mat4& P,
                                             const Mesh& mesh,
                                             float       znear,
                                             float lodMinPx,     // e.g. 1.0f (drop sub-pixel lines)
                                             int   maxLines = -1); // <=0 means no cap

  struct LineEx
  {
    Vec2f    a, b;   // screen-space
    float    za, zb; // NDC depth [0..1]
    uint32_t i0, i1; // vertex indices (for colors)
  };

  // Unoptimized, colored + depth
  std::vector<LineEx>
  buildProjectedLinesEx(const Mat4& V, const Mat4& P, const Mesh& mesh, float znear);

  // Optimized, colored + depth
  std::vector<LineEx> buildProjectedLinesExOpt(const Mat4& V,
                                               const Mat4& P,
                                               const Mesh& mesh,
                                               float       znear,
                                               float       lodMinPx,
                                               int         maxLines = -1);

private:
  int W = 1, H = 1;

  // per-frame caches
  std::vector<Vec4f> clipPos_;
  std::vector<Vec2f> screenPos_;
  std::vector<float> depthNDC_;

  // outputs
  std::vector<Line2f> outLines_;
  std::vector<LineEx> outLinesEx_;

  void reserveInternal(size_t nVerts);
};
