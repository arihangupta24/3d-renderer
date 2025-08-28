#include "core/Renderer.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>

#define MESH_POSITIONS vertices
#define MESH_EDGES edges

// helpers (mul(Mat4,Vec4f) must be provided by Math.h)
static inline Vec4f vadd(const Vec4f& a, const Vec4f& b)
{
  return Vec4f{a.x + b.x, a.y + b.y, a.z + b.z, a.w + b.w};
}
static inline Vec4f vsub(const Vec4f& a, const Vec4f& b)
{
  return Vec4f{a.x - b.x, a.y - b.y, a.z - b.z, a.w - b.w};
}
static inline Vec4f vscale(const Vec4f& a, float s)
{
  return Vec4f{a.x * s, a.y * s, a.z * s, a.w * s};
}

// Viewport clip (Cohen–Sutherland)
enum : uint8_t
{
  OUT_LEFT   = 1,
  OUT_RIGHT  = 2,
  OUT_BOTTOM = 4,
  OUT_TOP    = 8
};
static inline uint8_t viewportMask(int W, int H, float x, float y)
{
  uint8_t m = 0;
  if (x < 0)
    m |= OUT_LEFT;
  else if (x > float(W - 1))
    m |= OUT_RIGHT;
  if (y < 0)
    m |= OUT_TOP;
  else if (y > float(H - 1))
    m |= OUT_BOTTOM;
  return m;
}
static inline bool clipViewport(int W, int H, Vec2f& a, Vec2f& b)
{
  auto    outcode = [&](const Vec2f& p) { return viewportMask(W, H, p.x, p.y); };
  uint8_t c0 = outcode(a), c1 = outcode(b);
  while (true)
  {
    if (!(c0 | c1))
      return true; // both inside
    if (c0 & c1)
      return false; // outside on same side
    uint8_t out = c0 ? c0 : c1;
    float   x = 0, y = 0;
    if (out & OUT_TOP)
    {
      float t = (0.f - a.y) / (b.y - a.y);
      x       = a.x + t * (b.x - a.x);
      y       = 0.f;
    }
    else if (out & OUT_BOTTOM)
    {
      float yb = float(H - 1);
      float t  = (yb - a.y) / (b.y - a.y);
      x        = a.x + t * (b.x - a.x);
      y        = yb;
    }
    else if (out & OUT_RIGHT)
    {
      float xb = float(W - 1);
      float t  = (xb - a.x) / (b.x - a.x);
      y        = a.y + t * (b.y - a.y);
      x        = xb;
    }
    else
    {
      float t = (0.f - a.x) / (b.x - a.x);
      y       = a.y + t * (b.y - a.y);
      x       = 0.f;
    }
    if (out == c0)
    {
      a.x = x;
      a.y = y;
      c0  = outcode(a);
    }
    else
    {
      b.x = x;
      b.y = y;
      c1  = outcode(b);
    }
  }
}

// Near-plane clip in clip space (z=0). Returns false if both behind.
static inline bool clipNear(Vec4f& c0, Vec4f& c1)
{
  const bool aFront = (c0.z >= 0.f);
  const bool bFront = (c1.z >= 0.f);
  if (aFront && bFront)
    return true;
  if (!aFront && !bFront)
    return false;
  float t  = c0.z / (c0.z - c1.z);
  Vec4f ci = vadd(c0, vscale(vsub(c1, c0), t));
  if (!aFront)
    c0 = ci;
  else
    c1 = ci;
  return true;
}

void Renderer::reserveInternal(size_t nVerts)
{
  clipPos_.resize(nVerts);
  screenPos_.resize(nVerts);
  depthNDC_.resize(nVerts);
}

// ---------------- Unoptimized: draw EVERY edge ----------------
std::vector<Renderer::Line2f>
Renderer::buildProjectedLines(const Mat4& V, const Mat4& P, const Mesh& mesh, float /*znear*/)
{
  const auto&  pos   = mesh.MESH_POSITIONS;
  const auto&  edges = mesh.MESH_EDGES;
  const size_t N     = pos.size();
  if (N == 0 || edges.empty() || W <= 1 || H <= 1)
  {
    outLines_.clear();
    return outLines_;
  }
  if (clipPos_.size() != N)
    reserveInternal(N);

  const float sx = 0.5f * float(W), sy = 0.5f * float(H);
  const Mat4  VP = P * V;

  for (size_t i = 0; i < N; ++i)
  {
    const Vec3f& v   = pos[i];
    Vec4f        c   = mul(VP, Vec4f{v.x, v.y, v.z, 1.0f});
    clipPos_[i]      = c;
    const float invW = 1.0f / c.w;
    screenPos_[i]    = Vec2f{sx * (c.x * invW + 1.0f), sy * (1.0f - c.y * invW)};
    depthNDC_[i]     = c.z * invW;
  }

  outLines_.clear();
  outLines_.reserve(edges.size());

  for (size_t ei = 0, E = edges.size(); ei < E; ++ei)
  {
    const auto&    e  = edges[ei];
    const uint32_t i0 = uint32_t(e.first), i1 = uint32_t(e.second);
    if (i0 >= N || i1 >= N)
      continue;

    Vec4f c0 = clipPos_[i0], c1 = clipPos_[i1];
    if (!clipNear(c0, c1))
      continue;

    Vec2f a = screenPos_[i0], b = screenPos_[i1];
    if (c0.x != clipPos_[i0].x || c0.y != clipPos_[i0].y || c0.z != clipPos_[i0].z ||
        c0.w != clipPos_[i0].w)
    {
      float iw = 1.0f / c0.w;
      a        = {sx * (c0.x * iw + 1.0f), sy * (1.0f - c0.y * iw)};
    }
    if (c1.x != clipPos_[i1].x || c1.y != clipPos_[i1].y || c1.z != clipPos_[i1].z ||
        c1.w != clipPos_[i1].w)
    {
      float iw = 1.0f / c1.w;
      b        = {sx * (c1.x * iw + 1.0f), sy * (1.0f - c1.y * iw)};
    }

    if (clipViewport(W, H, a, b))
      outLines_.push_back({a, b});
  }

  return outLines_;
}

// ---------------- Optimized: LOD + optional cap ----------------
std::vector<Renderer::Line2f> Renderer::buildProjectedLinesOpt(
    const Mat4& V, const Mat4& P, const Mesh& mesh, float /*znear*/, float lodMinPx, int maxLines)
{
  const auto&  pos   = mesh.MESH_POSITIONS;
  const auto&  edges = mesh.MESH_EDGES;
  const size_t N     = pos.size();
  if (N == 0 || edges.empty() || W <= 1 || H <= 1)
  {
    outLines_.clear();
    return outLines_;
  }
  if (clipPos_.size() != N)
    reserveInternal(N);

  const float sx = 0.5f * float(W), sy = 0.5f * float(H);
  const Mat4  VP   = P * V;
  const float lod2 = lodMinPx * lodMinPx;

  for (size_t i = 0; i < N; ++i)
  {
    const Vec3f& v   = pos[i];
    Vec4f        c   = mul(VP, Vec4f{v.x, v.y, v.z, 1.0f});
    clipPos_[i]      = c;
    const float invW = 1.0f / c.w;
    screenPos_[i]    = Vec2f{sx * (c.x * invW + 1.0f), sy * (1.0f - c.y * invW)};
    depthNDC_[i]     = c.z * invW;
  }

  outLines_.clear();
  outLines_.reserve(edges.size());

  for (size_t ei = 0, E = edges.size(); ei < E; ++ei)
  {
    if (maxLines > 0 && (int)outLines_.size() >= maxLines)
      break;
    const auto&    e  = edges[ei];
    const uint32_t i0 = uint32_t(e.first), i1 = uint32_t(e.second);
    if (i0 >= N || i1 >= N)
      continue;

    Vec4f c0 = clipPos_[i0], c1 = clipPos_[i1];
    if (!clipNear(c0, c1))
      continue;

    Vec2f a = screenPos_[i0], b = screenPos_[i1];
    if (c0.x != clipPos_[i0].x || c0.y != clipPos_[i0].y || c0.z != clipPos_[i0].z ||
        c0.w != clipPos_[i0].w)
    {
      float iw = 1.0f / c0.w;
      a        = {sx * (c0.x * iw + 1.0f), sy * (1.0f - c0.y * iw)};
    }
    if (c1.x != clipPos_[i1].x || c1.y != clipPos_[i1].y || c1.z != clipPos_[i1].z ||
        c1.w != clipPos_[i1].w)
    {
      float iw = 1.0f / c1.w;
      b        = {sx * (c1.x * iw + 1.0f), sy * (1.0f - c1.y * iw)};
    }

    float dx = b.x - a.x, dy = b.y - a.y;
    if ((dx * dx + dy * dy) < lod2)
      continue; // drop tiny lines

    if (clipViewport(W, H, a, b))
      outLines_.push_back({a, b});
  }

  return outLines_;
}

// ---------------- Unoptimized (colored) ----------------
std::vector<Renderer::LineEx>
Renderer::buildProjectedLinesEx(const Mat4& V, const Mat4& P, const Mesh& mesh, float /*znear*/)
{
  const auto&  pos   = mesh.MESH_POSITIONS;
  const auto&  edges = mesh.MESH_EDGES;
  const size_t N     = pos.size();
  if (N == 0 || edges.empty() || W <= 1 || H <= 1)
  {
    outLinesEx_.clear();
    return outLinesEx_;
  }
  if (clipPos_.size() != N)
    reserveInternal(N);

  const float sx = 0.5f * float(W), sy = 0.5f * float(H);
  const Mat4  VP = P * V;

  for (size_t i = 0; i < N; ++i)
  {
    const Vec3f& v   = pos[i];
    Vec4f        c   = mul(VP, Vec4f{v.x, v.y, v.z, 1.0f});
    clipPos_[i]      = c;
    const float invW = 1.0f / c.w;
    screenPos_[i]    = Vec2f{sx * (c.x * invW + 1.0f), sy * (1.0f - c.y * invW)};
    depthNDC_[i]     = std::clamp(c.z * invW, 0.0f, 1.0f);
  }

  outLinesEx_.clear();
  outLinesEx_.reserve(edges.size());

  for (size_t ei = 0, E = edges.size(); ei < E; ++ei)
  {
    const auto&    e  = edges[ei];
    const uint32_t i0 = uint32_t(e.first), i1 = uint32_t(e.second);
    if (i0 >= N || i1 >= N)
      continue;

    Vec4f c0 = clipPos_[i0], c1 = clipPos_[i1];
    if (!clipNear(c0, c1))
      continue;

    Vec2f a = screenPos_[i0], b = screenPos_[i1];
    float za = depthNDC_[i0], zb = depthNDC_[i1];

    if (c0.x != clipPos_[i0].x || c0.y != clipPos_[i0].y || c0.z != clipPos_[i0].z ||
        c0.w != clipPos_[i0].w)
    {
      float iw = 1.0f / c0.w;
      a        = {sx * (c0.x * iw + 1.0f), sy * (1.0f - c0.y * iw)};
      za       = std::clamp(c0.z * iw, 0.0f, 1.0f);
    }
    if (c1.x != clipPos_[i1].x || c1.y != clipPos_[i1].y || c1.z != clipPos_[i1].z ||
        c1.w != clipPos_[i1].w)
    {
      float iw = 1.0f / c1.w;
      b        = {sx * (c1.x * iw + 1.0f), sy * (1.0f - c1.y * iw)};
      zb       = std::clamp(c1.z * iw, 0.0f, 1.0f);
    }

    if (clipViewport(W, H, a, b))
      outLinesEx_.push_back({a, b, za, zb, i0, i1});
  }

  return outLinesEx_;
}

// ---------------- Optimized (colored) ----------------
std::vector<Renderer::LineEx> Renderer::buildProjectedLinesExOpt(
    const Mat4& V, const Mat4& P, const Mesh& mesh, float /*znear*/, float lodMinPx, int maxLines)
{
  const auto&  pos   = mesh.MESH_POSITIONS;
  const auto&  edges = mesh.MESH_EDGES;
  const size_t N     = pos.size();
  if (N == 0 || edges.empty() || W <= 1 || H <= 1)
  {
    outLinesEx_.clear();
    return outLinesEx_;
  }
  if (clipPos_.size() != N)
    reserveInternal(N);

  const float sx = 0.5f * float(W), sy = 0.5f * float(H);
  const Mat4  VP   = P * V;
  const float lod2 = lodMinPx * lodMinPx;

  for (size_t i = 0; i < N; ++i)
  {
    const Vec3f& v   = pos[i];
    Vec4f        c   = mul(VP, Vec4f{v.x, v.y, v.z, 1.0f});
    clipPos_[i]      = c;
    const float invW = 1.0f / c.w;
    screenPos_[i]    = Vec2f{sx * (c.x * invW + 1.0f), sy * (1.0f - c.y * invW)};
    depthNDC_[i]     = std::clamp(c.z * invW, 0.0f, 1.0f);
  }

  outLinesEx_.clear();
  outLinesEx_.reserve(edges.size());

  for (size_t ei = 0, E = edges.size(); ei < E; ++ei)
  {
    if (maxLines > 0 && (int)outLinesEx_.size() >= maxLines)
      break;

    const auto&    e  = edges[ei];
    const uint32_t i0 = uint32_t(e.first), i1 = uint32_t(e.second);
    if (i0 >= N || i1 >= N)
      continue;

    Vec4f c0 = clipPos_[i0], c1 = clipPos_[i1];
    if (!clipNear(c0, c1))
      continue;

    Vec2f a = screenPos_[i0], b = screenPos_[i1];
    float za = depthNDC_[i0], zb = depthNDC_[i1];

    if (c0.x != clipPos_[i0].x || c0.y != clipPos_[i0].y || c0.z != clipPos_[i0].z ||
        c0.w != clipPos_[i0].w)
    {
      float iw = 1.0f / c0.w;
      a        = {sx * (c0.x * iw + 1.0f), sy * (1.0f - c0.y * iw)};
      za       = std::clamp(c0.z * iw, 0.0f, 1.0f);
    }
    if (c1.x != clipPos_[i1].x || c1.y != clipPos_[i1].y || c1.z != clipPos_[i1].z ||
        c1.w != clipPos_[i1].w)
    {
      float iw = 1.0f / c1.w;
      b        = {sx * (c1.x * iw + 1.0f), sy * (1.0f - c1.y * iw)};
      zb       = std::clamp(c1.z * iw, 0.0f, 1.0f);
    }

    float dx = b.x - a.x, dy = b.y - a.y;
    if ((dx * dx + dy * dy) < lod2)
      continue;

    if (clipViewport(W, H, a, b))
      outLinesEx_.push_back({a, b, za, zb, i0, i1});
  }

  return outLinesEx_;
}
