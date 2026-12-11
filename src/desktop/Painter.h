// The drawing interface of the desktop view: a few primitives that Direct2D (Windows) and Cairo +
// Pango (Linux) both have. Coordinates are in pixels, y down.
#pragma once
#include <string>
#include <vector>
#include <cstdint>

struct Color
{
  float r = 0, g = 0, b = 0, a = 1;
  constexpr Color() = default;
  constexpr Color(float r_, float g_, float b_, float a_ = 1.f) : r(r_), g(g_), b(b_), a(a_) {}
};

struct PointF
{
  float x = 0, y = 0;
  constexpr PointF() = default;
  constexpr PointF(float x_, float y_) : x(x_), y(y_) {}
};

struct RectF
{
  float left = 0, top = 0, right = 0, bottom = 0;
  constexpr RectF() = default;
  constexpr RectF(float l, float t, float r, float b) : left(l), top(t), right(r), bottom(b) {}
  bool Contains(float x, float y) const { return x >= left && x < right && y >= top && y < bottom; }
};

struct GradientStop { float pos; Color color; };

// What a shape is filled (or stroked) with: a solid color, or a linear or radial gradient.
// Gradients keep their end colors past their ends.
struct Paint
{
  enum Kind { Solid, Linear, Radial } kind = Solid;
  Color color;                    // Solid
  PointF p0, p1;                  // Linear: from p0 to p1. Radial: p0 = center
  float rx = 0, ry = 0;           // Radial: radii
  std::vector<GradientStop> stops;

  Paint(Color c) : color(c) {}    // (implicit: a color is a solid paint)
  static Paint LinearGradient(PointF from, PointF to, Color c0, Color c1, float stop1 = 1.f)
  {
    Paint p(c0);
    p.kind = Linear; p.p0 = from; p.p1 = to;
    p.stops = { { 0.f, c0 }, { stop1, c1 } };
    return p;
  }

  // Vertical gradient from y0 to y1
  static Paint VerticalGradient(float y0, float y1, Color c0, Color c1, float stop1 = 1.f)
  {
    return LinearGradient(PointF(0, y0), PointF(0, y1), c0, c1, stop1);
  }
};

// A closed outline of lines and elliptical arcs (each arc is the smaller one between its ends)
struct Path
{
  struct Seg { PointF to; float rx = 0, ry = 0; bool arc = false, clockwise = false; };
  PointF start;
  std::vector<Seg> segs;
  void MoveTo(PointF p) { start = p; segs.clear(); }
  void LineTo(PointF p) { segs.push_back({ p }); }
  void ArcTo(PointF p, float rx, float ry, bool clockwise) { segs.push_back({ p, rx, ry, true, clockwise }); }
};

enum class TextAlign { Leading, Trailing, Center };

struct TextFont
{
  std::wstring family;
  float size = 16;
  bool bold = false;      // semi-bold
  bool italic = false;
};

// A part of a text drawn in another color
struct TextSpan
{
  uint32_t start, len;
  Color color;
};

// Size of a one-line text (all zero if it can't be measured)
struct TextMetrics { float width = 0, height = 0, baseline = 0; };

class TextMeasure
{
public:
  virtual TextMetrics Measure(const std::wstring& s, const TextFont& font) = 0;
  float Width(const std::wstring& s, const TextFont& font) { return Measure(s, font).width; }
protected:
  ~TextMeasure() = default;
};

class Painter : public TextMeasure
{
public:
  virtual void Clear(Color c) = 0;
  virtual void FillRect(const RectF& r, const Paint& p) = 0;
  virtual void FillRoundedRect(const RectF& r, float rx, float ry, const Paint& p) = 0;
  virtual void StrokeRoundedRect(const RectF& r, float rx, float ry, const Paint& p, float width) = 0;
  virtual void DrawLine(PointF a, PointF b, Color c, float width) = 0;
  virtual void FillPath(const Path& path, const Paint& p) = 0;

  // Axis-aligned clip, not antialiased
  virtual void PushClip(const RectF& r) = 0;
  virtual void PopClip() = 0;

  // Draws text inside rc, vertically centered; the font shrinks if the text is too wide (lines
  // separated by '\n' are allowed). charRanges (optional) gets the horizontal extent of every
  // character, in the same coordinates.
  virtual void DrawString(const std::wstring& s, const RectF& rc, const TextFont& font, Color color, TextAlign align,
                        std::vector<std::pair<float, float>>* charRanges = nullptr, const TextSpan* span = nullptr) = 0;
protected:
  ~Painter() = default;
};
