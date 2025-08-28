#include <QTimer>

#include <QApplication>
#include <QElapsedTimer>
#include <QFileDialog>
#include <QImage>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QWheelEvent>
#include <QWidget>
#include <algorithm>
#include <cmath>
#include <limits>
#include <random>
#include <string>
#include <vector>

#include "core/Camera.h"
#include "core/Image.h"
#include "core/Math.h"
#include "core/ObjLoader.h"
#include "core/Renderer.h"

static RGB hsv2rgb(float h, float s, float v)
{
  h       = std::fmod(std::max(0.f, h), 1.f) * 6.f;
  int   i = int(h);
  float f = h - i, p = v * (1 - s), q = v * (1 - s * f), t = v * (1 - s * (1 - f));
  float r = 0, g = 0, b = 0;
  switch (i)
  {
  case 0:
    r = v;
    g = t;
    b = p;
    break;
  case 1:
    r = q;
    g = v;
    b = p;
    break;
  case 2:
    r = p;
    g = v;
    b = t;
    break;
  case 3:
    r = p;
    g = q;
    b = v;
    break;
  case 4:
    r = t;
    g = p;
    b = v;
    break;
  default:
    r = v;
    g = p;
    b = q;
    break;
  }
  return RGB{
      (uint8_t)std::lround(r * 255), (uint8_t)std::lround(g * 255), (uint8_t)std::lround(b * 255)};
}

class RenderWidget : public QWidget
{
  Q_OBJECT
public:
  explicit RenderWidget(const QString& objPath, QWidget* parent = nullptr)
      : QWidget(parent), renderer_(width(), height())
  {
    setFocusPolicy(Qt::StrongFocus);
    setMouseTracking(true);
    setMinimumSize(640, 360);

    if (!objPath.isEmpty())
    {
      loadOBJ(objPath.toStdString(), mesh_);
    }
    else
    {
      QString fn = QFileDialog::getOpenFileName(this, "Open OBJ", ".", "OBJ files (*.obj)");
      if (!fn.isEmpty())
        loadOBJ(fn.toStdString(), mesh_);
    }
    computeBBox();
    rebuildVertexColors();

    timer_ = new QTimer(this);
    connect(timer_, &QTimer::timeout, this, [this] { update(); });
    timer_->start(16);
    fpsTimer_.start();
  }

protected:
  void resizeEvent(QResizeEvent*) override
  {
    renderer_.resize(width(), height());
    img_.resize(width(), height());
  }

  void mousePressEvent(QMouseEvent* e) override
  {
    lastPos_ = e->pos();
    if (e->button() == Qt::LeftButton)
      rotating_ = true;
    if (e->button() == Qt::RightButton)
      panning_ = true;
  }
  void mouseReleaseEvent(QMouseEvent* e) override
  {
    if (e->button() == Qt::LeftButton)
      rotating_ = false;
    if (e->button() == Qt::RightButton)
      panning_ = false;
  }
  void mouseMoveEvent(QMouseEvent* e) override
  {
    QPoint p = e->pos();
    QPoint d = p - lastPos_;
    lastPos_ = p;
    if (rotating_)
    {
      cam_.yaw += d.x() * 0.005f;
      cam_.pitch += d.y() * 0.005f;
      cam_.pitch = std::clamp(cam_.pitch, -1.5f, 1.5f);
    }
    else if (panning_)
    {
      float sx = 2.0f * cam_.radius * std::tan(cam_.fovY * 0.5f) / std::max(1, width());
      float sy = 2.0f * cam_.radius * std::tan(cam_.fovY * 0.5f) / std::max(1, height());
      float cy = std::cos(cam_.yaw), syaw = std::sin(cam_.yaw);
      float cp = std::cos(cam_.pitch), sp = std::sin(cam_.pitch);
      Vec3f forward{cy * cp, sp, syaw * cp};
      Vec3f right{-syaw, 0.0f, cy};
      Vec3f up    = normalize(cross(right, forward));
      cam_.target = cam_.target - right * (d.x() * sx) + up * (d.y() * sy);
    }
  }
  void wheelEvent(QWheelEvent* e) override
  {
    float steps = e->angleDelta().y() / 120.0f;
    cam_.radius *= std::pow(0.9f, steps);
    cam_.radius = std::clamp(cam_.radius, 0.1f, 1e6f);
  }
  void keyPressEvent(QKeyEvent* e) override
  {
    switch (e->key())
    {
    case Qt::Key_E:
      colored_ = !colored_;
      break; // vertex-color gradient ON/OFF
    case Qt::Key_Q:
      palette_ = (palette_ + 1) % 2;
      rebuildVertexColors();
      break; // cycle simple palettes ONLY
    case Qt::Key_S:
      styled_ = !styled_;
      rebuildVertexColors();
      break; // toggle position-based style
    case Qt::Key_G:
      optimized_ = !optimized_;
      break; // toggle optimized/unoptimized
    case Qt::Key_Space:
      cam_.perspective = !cam_.perspective;
      break; // projection
    default:
      QWidget::keyPressEvent(e);
      return;
    }
  }

  void paintEvent(QPaintEvent*) override
  {
    if (img_.w != width() || img_.h != height())
    {
      img_.resize(width(), height());
      renderer_.resize(width(), height());
    }

    Mat4 V = cam_.view();
    Mat4 P = cam_.projection(float(std::max(1, width())) / float(std::max(1, height())));

    img_.clear(10, 10, 14);
    if (!colored_)
    {
      if (optimized_)
      {
        auto lines      = renderer_.buildProjectedLinesOpt(V, P, mesh_, cam_.znear, lodPx_, cap_);
        const uint8_t R = 230, G = 230, B = 240;
        for (const auto& ln : lines)
        {
          const int x0 = (int)std::lround(ln.a.x), y0 = (int)std::lround(ln.a.y);
          const int x1 = (int)std::lround(ln.b.x), y1 = (int)std::lround(ln.b.y);
          drawLine(img_, x0, y0, x1, y1, R, G, B);
        }
      }
      else
      {
        auto          lines = renderer_.buildProjectedLines(V, P, mesh_, cam_.znear);
        const uint8_t R = 230, G = 230, B = 240;
        for (const auto& ln : lines)
        {
          const int x0 = (int)std::lround(ln.a.x), y0 = (int)std::lround(ln.a.y);
          const int x1 = (int)std::lround(ln.b.x), y1 = (int)std::lround(ln.b.y);
          drawLine(img_, x0, y0, x1, y1, R, G, B);
        }
      }
    }
    else
    {
      img_.beginFrame(6, 6, 10, std::numeric_limits<float>::infinity());
      if (optimized_)
      {
        auto lines = renderer_.buildProjectedLinesExOpt(V, P, mesh_, cam_.znear, lodPx_, cap_);
        for (const auto& ln : lines)
        {
          RGB       c0 = vcolor_[ln.i0], c1 = vcolor_[ln.i1];
          const int x0 = (int)std::lround(ln.a.x), y0 = (int)std::lround(ln.a.y);
          const int x1 = (int)std::lround(ln.b.x), y1 = (int)std::lround(ln.b.y);
          drawLineGZ(img_, x0, y0, ln.za, x1, y1, ln.zb, c0, c1);
        }
      }
      else
      {
        auto lines = renderer_.buildProjectedLinesEx(V, P, mesh_, cam_.znear);
        for (const auto& ln : lines)
        {
          RGB       c0 = vcolor_[ln.i0], c1 = vcolor_[ln.i1];
          const int x0 = (int)std::lround(ln.a.x), y0 = (int)std::lround(ln.a.y);
          const int x1 = (int)std::lround(ln.b.x), y1 = (int)std::lround(ln.b.y);
          drawLineGZ(img_, x0, y0, ln.za, x1, y1, ln.zb, c0, c1);
        }
      }
    }

    QImage   qimg(img_.data.data(), img_.w, img_.h, img_.w * 3, QImage::Format_RGB888);
    QPainter p(this);
    p.drawImage(0, 0, qimg);

    // HUD
    frames_++;
    qint64 ms = fpsTimer_.elapsed();
    if (ms >= 500)
    {
      fps_    = double(frames_) * 1000.0 / double(ms);
      frames_ = 0;
      fpsTimer_.restart();
    }
    p.setPen(QColor(200, 200, 200));
    p.drawText(10,
               20,
               QString("FPS %1 | %2 | Opt:%3 | Colors:%4 | Style:%5 | LOD=%6 cap=%7")
                   .arg(fps_, 0, 'f', 1)
                   .arg(cam_.perspective ? "persp" : "ortho")
                   .arg(optimized_ ? "ON" : "OFF")
                   .arg(colored_ ? "ON" : "OFF")
                   .arg(styled_ ? "ON" : "OFF")
                   .arg(lodPx_)
                   .arg(cap_));
  }

private:
  void computeBBox()
  {
    if (mesh_.vertices.empty())
    {
      bboxMin_ = {0, 0, 0};
      bboxMax_ = {1, 1, 1};
      return;
    }
    bboxMin_ = bboxMax_ = mesh_.vertices[0];
    for (auto& v : mesh_.vertices)
    {
      bboxMin_.x = std::min(bboxMin_.x, v.x);
      bboxMax_.x = std::max(bboxMax_.x, v.x);
      bboxMin_.y = std::min(bboxMin_.y, v.y);
      bboxMax_.y = std::max(bboxMax_.y, v.y);
      bboxMin_.z = std::min(bboxMin_.z, v.z);
      bboxMax_.z = std::max(bboxMax_.z, v.z);
    }
  }

  void rebuildVertexColors()
  {
    vcolor_.assign(mesh_.vertices.size(), RGB{255, 255, 255});
    if (mesh_.vertices.empty())
      return;

    if (styled_)
    {
      // "Shader" look moved here: position-based gradient across the model bbox.
      Vec3f ext = bboxMax_ - bboxMin_;
      float sx  = (ext.x != 0.f) ? 1.f / ext.x : 0.f;
      float sy  = (ext.y != 0.f) ? 1.f / ext.y : 0.f;
      float sz  = (ext.z != 0.f) ? 1.f / ext.z : 0.f;
      for (size_t i = 0; i < vcolor_.size(); ++i)
      {
        Vec3f p    = mesh_.vertices[i] - bboxMin_;
        float r    = std::clamp(p.x * sx, 0.f, 1.f);
        float g    = std::clamp(p.y * sy, 0.f, 1.f);
        float b    = std::clamp(p.z * sz, 0.f, 1.f);
        vcolor_[i] = RGB{(uint8_t)std::lround(r * 255),
                         (uint8_t)std::lround(g * 255),
                         (uint8_t)std::lround(b * 255)};
      }
      return;
    }

    // Simple palettes (Q cycles through these only)
    if (palette_ == 0)
    { // index-rainbow
      const float gr = 0.61803398875f;
      for (size_t i = 0; i < vcolor_.size(); ++i)
      {
        float h    = std::fmod(i * gr, 1.0f);
        vcolor_[i] = hsv2rgb(h, 0.8f, 0.95f);
      }
    }
    else
    { // random stable
      std::mt19937                       rng(12345);
      std::uniform_int_distribution<int> U(80, 255);
      for (size_t i = 0; i < vcolor_.size(); ++i)
        vcolor_[i] = RGB{(uint8_t)U(rng), (uint8_t)U(rng), (uint8_t)U(rng)};
    }
  }

  // state
  Renderer    renderer_{1, 1};
  Image       img_;
  Mesh        mesh_;
  CameraOrbit cam_;

  // modes & knobs
  bool  optimized_ = true;   // G toggles
  bool  colored_   = false;  // E toggles
  bool  styled_    = false;  // S toggles (moved from Q)
  int   palette_   = 0;      // Q cycles (0..1)
  float lodPx_     = 1.0f;   // used only in optimized mode
  int   cap_       = 700000; // soft cap, optimized mode

  // coloring helpers
  std::vector<RGB> vcolor_;
  Vec3f            bboxMin_{}, bboxMax_{};

  // HUD
  QTimer*       timer_ = nullptr;
  QElapsedTimer fpsTimer_;
  int           frames_ = 0;
  double        fps_    = 0.0;

  // interaction
  bool   rotating_ = false, panning_ = false;
  QPoint lastPos_;
};

int main(int argc, char** argv)
{
  QApplication app(argc, argv);
  QString      objPath;
  if (argc >= 2)
    objPath = argv[1];
  RenderWidget w(objPath);
  w.setWindowTitle("Wireframe Viewer — G:opt  E:colors  Q:palette  S:style  Space:proj");
  w.resize(1280, 720);
  w.show();
  return app.exec();
}

#include "render-gui.moc"
