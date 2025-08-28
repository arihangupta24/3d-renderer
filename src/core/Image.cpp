#include "Image.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <fstream>
#include <vector>

// Minimal PNG (RGB8, uncompressed zlib)
static inline void be32(std::vector<uint8_t>& out, uint32_t v)
{
  out.push_back(uint8_t((v >> 24) & 0xFF));
  out.push_back(uint8_t((v >> 16) & 0xFF));
  out.push_back(uint8_t((v >> 8) & 0xFF));
  out.push_back(uint8_t(v & 0xFF));
}
static uint32_t crc32_update(uint32_t crc, const uint8_t* buf, size_t len)
{
  static uint32_t table[256];
  static bool     init = false;
  if (!init)
  {
    for (uint32_t i = 0; i < 256; ++i)
    {
      uint32_t c = i;
      for (int k = 0; k < 8; ++k)
        c = (c & 1) ? (0xEDB88320u ^ (c >> 1)) : (c >> 1);
      table[i] = c;
    }
    init = true;
  }
  crc ^= 0xFFFFFFFFu;
  for (size_t i = 0; i < len; ++i)
    crc = table[(crc ^ buf[i]) & 0xFFu] ^ (crc >> 8);
  return crc ^= 0xFFFFFFFFu;
}
static uint32_t adler32(const uint8_t* d, size_t n)
{
  const uint32_t MOD = 65521u;
  uint32_t       a = 1, b = 0;
  while (n)
  {
    size_t t = std::min(n, size_t(5552));
    for (size_t i = 0; i < t; ++i)
    {
      a += d[i];
      b += a;
    }
    a %= MOD;
    b %= MOD;
    d += t;
    n -= t;
  }
  return (b << 16) | a;
}
static void write_chunk(std::ofstream& f, const char type[4], const std::vector<uint8_t>& data)
{
  uint32_t len     = uint32_t(data.size());
  uint8_t  lenb[4] = {uint8_t((len >> 24) & 0xFF),
                      uint8_t((len >> 16) & 0xFF),
                      uint8_t((len >> 8) & 0xFF),
                      uint8_t(len & 0xFF)};
  f.write((char*)lenb, 4);
  f.write(type, 4);
  if (!data.empty())
    f.write((const char*)data.data(), data.size());
  uint32_t crc = 0;
  crc          = crc32_update(crc, (const uint8_t*)type, 4);
  if (!data.empty())
    crc = crc32_update(crc, data.data(), data.size());
  uint8_t crcb[4] = {uint8_t((crc >> 24) & 0xFF),
                     uint8_t((crc >> 16) & 0xFF),
                     uint8_t((crc >> 8) & 0xFF),
                     uint8_t(crc & 0xFF)};
  f.write((char*)crcb, 4);
}
static void zlib_write_uncompressed(std::vector<uint8_t>& out, const uint8_t* src, size_t len)
{
  out.push_back(0x78);
  out.push_back(0x01);
  size_t pos = 0;
  while (pos < len)
  {
    size_t   rem    = len - pos;
    uint16_t chunk  = uint16_t(std::min<size_t>(rem, 65535));
    uint8_t  bfinal = (pos + chunk >= len) ? 1 : 0;
    out.push_back(bfinal);
    uint16_t L = chunk, NL = ~L;
    out.push_back(uint8_t(L & 0xFF));
    out.push_back(uint8_t((L >> 8) & 0xFF));
    out.push_back(uint8_t(NL & 0xFF));
    out.push_back(uint8_t((NL >> 8) & 0xFF));
    out.insert(out.end(), src + pos, src + pos + chunk);
    pos += chunk;
  }
  be32(out, adler32(src, len));
}
bool savePNG(const std::string& path, const Image& img)
{
  if (img.w <= 0 || img.h <= 0 || img.data.size() != size_t(img.w) * size_t(img.h) * 3u)
    return false;
  const size_t         stride = size_t(img.w) * 3u;
  std::vector<uint8_t> scan;
  scan.reserve((stride + 1) * size_t(img.h));
  for (int y = 0; y < img.h; ++y)
  {
    scan.push_back(0);
    const uint8_t* row = &img.data[size_t(y) * stride];
    scan.insert(scan.end(), row, row + stride);
  }
  std::vector<uint8_t> z;
  z.reserve(scan.size() + 8);
  zlib_write_uncompressed(z, scan.data(), scan.size());
  std::ofstream f(path, std::ios::binary);
  if (!f)
    return false;
  const uint8_t sig[8] = {137, 80, 78, 71, 13, 10, 26, 10};
  f.write((const char*)sig, 8);
  std::vector<uint8_t> ihdr;
  ihdr.reserve(13);
  be32(ihdr, uint32_t(img.w));
  be32(ihdr, uint32_t(img.h));
  ihdr.push_back(8);
  ihdr.push_back(2);
  ihdr.push_back(0);
  ihdr.push_back(0);
  ihdr.push_back(0);
  write_chunk(f, "IHDR", ihdr);
  write_chunk(f, "IDAT", z);
  std::vector<uint8_t> empty;
  write_chunk(f, "IEND", empty);
  return f.good();
}

void drawLine(Image& im, int x0, int y0, int x1, int y1, uint8_t r, uint8_t g, uint8_t b)
{
  auto plot  = [&](int x, int y) { im.put(x, y, r, g, b); };
  bool steep = std::abs(y1 - y0) > std::abs(x1 - x0);
  if (steep)
  {
    std::swap(x0, y0);
    std::swap(x1, y1);
  }
  if (x0 > x1)
  {
    std::swap(x0, x1);
    std::swap(y0, y1);
  }
  int dx = x1 - x0, dy = std::abs(y1 - y0), err = dx / 2, ystep = (y0 < y1) ? 1 : -1, y = y0;
  for (int x = x0; x <= x1; ++x)
  {
    if (steep)
      plot(y, x);
    else
      plot(x, y);
    err -= dy;
    if (err < 0)
    {
      y += ystep;
      err += dx;
    }
  }
}

void drawLineGZ(Image& im, int x0, int y0, float z0, int x1, int y1, float z1, RGB c0, RGB c1)
{
  bool steep = std::abs(y1 - y0) > std::abs(x1 - x0);
  if (steep)
  {
    std::swap(x0, y0);
    std::swap(x1, y1);
  }
  if (x0 > x1)
  {
    std::swap(x0, x1);
    std::swap(y0, y1);
    std::swap(z0, z1);
    std::swap(c0, c1);
  }

  int dx    = x1 - x0;
  int dy    = std::abs(y1 - y0);
  int err   = dx / 2;
  int ystep = (y0 < y1) ? 1 : -1;
  int y     = y0;

  const int steps = std::max(1, dx);
  for (int x = x0, i = 0; x <= x1; ++x, ++i)
  {
    float   t  = steps > 1 ? float(i) / float(steps) : 0.0f;
    float   z  = (1.0f - t) * z0 + t * z1;
    float   rf = (1.0f - t) * float(c0.r) + t * float(c1.r);
    float   gf = (1.0f - t) * float(c0.g) + t * float(c1.g);
    float   bf = (1.0f - t) * float(c0.b) + t * float(c1.b);
    uint8_t rr = (uint8_t)std::lround(std::clamp(rf, 0.f, 255.f));
    uint8_t gg = (uint8_t)std::lround(std::clamp(gf, 0.f, 255.f));
    uint8_t bb = (uint8_t)std::lround(std::clamp(bf, 0.f, 255.f));

    if (steep)
      im.ztestAndPut(y, x, z, rr, gg, bb);
    else
      im.ztestAndPut(x, y, z, rr, gg, bb);

    err -= dy;
    if (err < 0)
    {
      y += ystep;
      err += dx;
    }
  }
}
