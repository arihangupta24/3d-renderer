#include <algorithm>
#include <cmath>
#include <cstdint>
#include <fstream>
#include <iostream>
#include <limits>
#include <sstream>
#include <string>
#include <vector>

#include "core/Camera.h"
#include "core/Image.h"
#include "core/Math.h"
#include "core/ObjLoader.h"
#include "core/Renderer.h"

static bool endsWith(const std::string& s, const char* suf)
{
  const size_t n = s.size(), m = std::char_traits<char>::length(suf);
  return n >= m && s.compare(n - m, m, suf) == 0;
}
static bool isFlag(const char* s)
{
  return s && s[0] == '-';
}

static void usage(const char* exe)
{
  std::cerr << "Usage:\n"
            << "  # (A) Fully flagged\n"
            << "  " << exe << " --input in.obj --output out.png [--eye ex ey ez]\n"
            << "       [--size W H] [--perspective | --ortho scale] [--fov deg]\n"
            << "       [--optimized] [--lod px] [--cap N]\n\n"
            << "  # (B) Hybrid: input + output first, then flags\n"
            << "  " << exe << " in.obj out.png [--eye ex ey ez] [--size W H] ...\n\n"
            << "  # (C) Legacy positional camera\n"
            << "  " << exe << " in.obj ex ey ez perspective|orthographic out.png\n";
}

int main(int argc, char** argv)
{
  std::string inPath, outPath;
  int         W = 1200, H = 900;

  // camera
  CameraOrbit cam;
  bool        eyeSet = false;

  // optional optimized CLI path (defaults OFF)
  bool  optimized = false;
  float lodPx     = 1.0f; // drop lines shorter than this (pixels) in optimized mode
  int   cap       = -1;   // soft cap on number of lines (<=0 disables)

  // ---------- (B) Hybrid pre-scan: "in.obj out.png" at the start ----------
  int startIdx = 1;
  if (argc >= 3 && !isFlag(argv[1]) && !isFlag(argv[2]))
  {
    std::string a1 = argv[1], a2 = argv[2];
    if (endsWith(a1, ".obj") && endsWith(a2, ".png"))
    {
      inPath   = a1;
      outPath  = a2;
      startIdx = 3; // flags continue after the two positional names
    }
  }

  // ---------- Parse flags (works for both (A) and (B)) ----------
  for (int i = startIdx; i < argc; ++i)
  {
    std::string a    = argv[i];
    auto        need = [&](int n)
    {
      if (i + n >= argc)
      {
        usage(argv[0]);
        std::exit(2);
      }
    };

    if (a == "--input" || a == "-i")
    {
      need(1);
      inPath = argv[++i];
      continue;
    }
    if (a == "--output" || a == "-o")
    {
      need(1);
      outPath = argv[++i];
      continue;
    }
    if (a == "--size")
    {
      need(2);
      W = std::stoi(argv[++i]);
      H = std::stoi(argv[++i]);
      continue;
    }
    if (a == "--eye")
    {
      need(3);
      float ex = std::stof(argv[++i]), ey = std::stof(argv[++i]), ez = std::stof(argv[++i]);
      Vec3f e{ex, ey, ez};
      Vec3f d    = e - cam.target;
      cam.radius = length(d);
      cam.pitch  = std::asin(std::clamp(d.y / std::max(1e-6f, cam.radius), -1.0f, 1.0f));
      cam.yaw    = std::atan2(d.z, d.x);
      eyeSet     = true;
      continue;
    }
    if (a == "--perspective")
    {
      cam.perspective = true;
      continue;
    }
    if (a == "--ortho")
    {
      need(1);
      cam.perspective = false;
      cam.orthoScale  = std::stof(argv[++i]);
      continue;
    }
    if (a == "--fov")
    {
      need(1);
      cam.fovY = std::stof(argv[++i]) * 3.14159265f / 180.0f;
      continue;
    }

    if (a == "--optimized")
    {
      optimized = true;
      continue;
    }
    if (a == "--lod")
    {
      need(1);
      lodPx = std::max(0.0f, std::stof(argv[++i]));
      continue;
    }
    if (a == "--cap")
    {
      need(1);
      cap = std::stoi(argv[++i]);
      continue;
    }

    // Unknown token that isn't a flag — fall through; may be handled by (C)
  }

  // ---------- (C) Legacy 6-arg positional camera form ----------
  // Only attempt if in/out are still missing AND we didn't do hybrid AND it looks like 6 args.
  if (inPath.empty() && outPath.empty() && argc == 7 && !isFlag(argv[1]))
  {
    // argv: [1]=in.obj [2]=ex [3]=ey [4]=ez [5]=projection [6]=out.png
    if (endsWith(argv[1], ".obj") && endsWith(argv[6], ".png"))
    {
      inPath         = argv[1];
      outPath        = argv[6];
      float       ex = std::stof(argv[2]), ey = std::stof(argv[3]), ez = std::stof(argv[4]);
      std::string proj = argv[5];
      Vec3f       e{ex, ey, ez};
      Vec3f       d   = e - cam.target;
      cam.radius      = length(d);
      cam.pitch       = std::asin(std::clamp(d.y / std::max(1e-6f, cam.radius), -1.0f, 1.0f));
      cam.yaw         = std::atan2(d.z, d.x);
      eyeSet          = true;
      cam.perspective = (proj == "perspective" || proj == "persp");
      if (!cam.perspective)
        cam.orthoScale = 1.0f; // default ortho scale if not specified
    }
  }

  if (inPath.empty() || outPath.empty())
  {
    usage(argv[0]);
    return 1;
  }

  Mesh mesh;
  if (!loadOBJ(inPath, mesh))
  {
    std::cerr << "Failed to load OBJ: " << inPath << "\n";
    return 3;
  }

  Renderer renderer(W, H);
  Mat4     V = cam.view();
  Mat4     P = cam.projection(float(W) / float(H));

  // build lines
  std::vector<Renderer::Line2f> lines;
  if (optimized)
  {
    lines = renderer.buildProjectedLinesOpt(V, P, mesh, cam.znear, lodPx, cap);
  }
  else
  {
    lines = renderer.buildProjectedLines(V, P, mesh, cam.znear);
  }

  // draw & save
  Image img(W, H);
  img.clear(10, 10, 14);
  const uint8_t R = 230, G = 230, B = 240;
  for (const auto& ln : lines)
  {
    const int x0 = (int)std::lround(ln.a.x);
    const int y0 = (int)std::lround(ln.a.y);
    const int x1 = (int)std::lround(ln.b.x);
    const int y1 = (int)std::lround(ln.b.y);
    drawLine(img, x0, y0, x1, y1, R, G, B);
  }

  if (!saveImage(outPath, img))
  {
    std::cerr << "Failed to save PNG: " << outPath << "\n";
    return 5;
  }
  std::cout << "Wrote " << outPath << " (" << W << "x" << H
            << ")  mode=" << (optimized ? "optimized" : "unoptimized") << "  lod=" << lodPx
            << "  cap=" << cap << (eyeSet ? "  (eye set)" : "") << "\n";
  return 0;
}
