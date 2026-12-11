#include "D2DPainter.h"
#include <cmath>

static D2D1_COLOR_F DC(Color c) { return D2D1::ColorF(c.r, c.g, c.b, c.a); }
static D2D1_RECT_F DR(const RectF& r) { return D2D1::RectF(r.left, r.top, r.right, r.bottom); }
static D2D1_POINT_2F DP(PointF p) { return D2D1::Point2F(p.x, p.y); }

// A new device context (after device loss): brushes and gradients are recreated for it
void D2DPainter::SetContext(ID2D1DeviceContext* ctx)
{
  if (_brush) { _brush->Release(); _brush = nullptr; }
  if (_spanBrush) { _spanBrush->Release(); _spanBrush = nullptr; }
  ClearGradients();
  _rt = ctx;
  if (_rt)
  {
    _rt->CreateSolidColorBrush(D2D1::ColorF(0, 0, 0, 1), &_brush);
    _rt->CreateSolidColorBrush(D2D1::ColorF(0, 0, 0, 1), &_spanBrush);
  }
}

// Text formats (font changes) and gradients dropped
void D2DPainter::ClearCaches()
{
  for (auto& f : _formats) f.second->Release();
  _formats.clear();
  ClearGradients();
}

void D2DPainter::ClearGradients()
{
  for (auto& g : _gradients) g.second->Release();
  _gradients.clear();
}

// Cached text format per font / weight / style (the size is set per layout)
IDWriteTextFormat* D2DPainter::GetFormat(const std::wstring& font, bool bold, bool italic)
{
  std::wstring key = font + (bold ? L"|b" : L"|n") + (italic ? L"i" : L"");
  auto it = _formats.find(key);
  if (it != _formats.end()) return it->second;

  IDWriteTextFormat* fmt = nullptr;
  if (FAILED(_dw->CreateTextFormat(font.c_str(), nullptr,
      bold ? DWRITE_FONT_WEIGHT_SEMI_BOLD : DWRITE_FONT_WEIGHT_NORMAL,
      italic ? DWRITE_FONT_STYLE_ITALIC : DWRITE_FONT_STYLE_NORMAL,
      DWRITE_FONT_STRETCH_NORMAL, 16.f, L"en-us", &fmt)))
    return nullptr;
  fmt->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
  _formats[key] = fmt;
  return fmt;
}

// A brush for a Paint: the shared solid brush, or a new gradient brush on a cached stop collection (ReleaseBrush after use)
ID2D1Brush* D2DPainter::GetBrush(const Paint& p)
{
  if (p.kind == Paint::Solid)
  {
    _brush->SetColor(DC(p.color));
    return _brush;
  }

  // Stop positions rounded to 1/64 of the gradient. Some depend on the geometry (the digit key
  // band's fade, the wide layout's accent line), so with exact positions every window size made
  // new collections and kept flushing the cache while resizing. 1/64 is a pixel or two.
  auto snap = [](float pos) { return std::round(pos * 64.f) / 64.f; };
  std::vector<float> key;
  key.reserve(p.stops.size() * 5);
  for (const GradientStop& s : p.stops)
    key.insert(key.end(), { s.color.r, s.color.g, s.color.b, s.color.a, snap(s.pos) });

  ID2D1GradientStopCollection* coll = nullptr;
  auto it = _gradients.find(key);
  if (it != _gradients.end()) coll = it->second;
  else
  {
    std::vector<D2D1_GRADIENT_STOP> stops;
    for (const GradientStop& s : p.stops) stops.push_back({ snap(s.pos), DC(s.color) });
    if (FAILED(_rt->CreateGradientStopCollection(stops.data(), (UINT32)stops.size(), &coll))) return nullptr;

    if (_gradients.size() >= 64) ClearGradients();    // (a frame needs a few dozen at most)
    _gradients[key] = coll;
  }

  if (p.kind == Paint::Linear)
  {
    ID2D1LinearGradientBrush* br = nullptr;
    _rt->CreateLinearGradientBrush(D2D1::LinearGradientBrushProperties(DP(p.p0), DP(p.p1)), coll, &br);
    return br;
  }

  ID2D1RadialGradientBrush* br = nullptr;
  _rt->CreateRadialGradientBrush(D2D1::RadialGradientBrushProperties(DP(p.p0), D2D1::Point2F(0, 0), p.rx, p.ry), coll, &br);
  return br;
}

void D2DPainter::Clear(Color c) { _rt->Clear(DC(c)); }

void D2DPainter::FillRect(const RectF& r, const Paint& p)
{
  if (ID2D1Brush* b = GetBrush(p)) { _rt->FillRectangle(DR(r), b); ReleaseBrush(b); }
}

void D2DPainter::FillRoundedRect(const RectF& r, float rx, float ry, const Paint& p)
{
  if (ID2D1Brush* b = GetBrush(p)) { _rt->FillRoundedRectangle(D2D1::RoundedRect(DR(r), rx, ry), b); ReleaseBrush(b); }
}

void D2DPainter::StrokeRoundedRect(const RectF& r, float rx, float ry, const Paint& p, float width)
{
  if (ID2D1Brush* b = GetBrush(p)) { _rt->DrawRoundedRectangle(D2D1::RoundedRect(DR(r), rx, ry), b, width); ReleaseBrush(b); }
}

void D2DPainter::DrawLine(PointF a, PointF b, Color c, float width)
{
  _brush->SetColor(DC(c));
  _rt->DrawLine(DP(a), DP(b), _brush, width);
}

// A closed figure of lines and arcs
void D2DPainter::FillPath(const Path& path, const Paint& p)
{
  ID2D1PathGeometry* geo = nullptr;
  ID2D1GeometrySink* sink = nullptr;
  if (FAILED(_d2d->CreatePathGeometry(&geo))) return;
  if (FAILED(geo->Open(&sink))) { geo->Release(); return; }

  sink->BeginFigure(DP(path.start), D2D1_FIGURE_BEGIN_FILLED);
  for (const Path::Seg& s : path.segs)
  {
    if (s.arc)
      sink->AddArc(D2D1::ArcSegment(DP(s.to), D2D1::SizeF(s.rx, s.ry), 0,
                                    s.clockwise ? D2D1_SWEEP_DIRECTION_CLOCKWISE : D2D1_SWEEP_DIRECTION_COUNTER_CLOCKWISE,
                                    D2D1_ARC_SIZE_SMALL));
    else
      sink->AddLine(DP(s.to));
  }

  sink->EndFigure(D2D1_FIGURE_END_CLOSED);
  sink->Close();
  sink->Release();
  if (ID2D1Brush* b = GetBrush(p)) { _rt->FillGeometry(geo, b); ReleaseBrush(b); }
  geo->Release();
}

void D2DPainter::PushClip(const RectF& r) { _rt->PushAxisAlignedClip(DR(r), D2D1_ANTIALIAS_MODE_ALIASED); }
void D2DPainter::PopClip() { _rt->PopAxisAlignedClip(); }

// Text in rc, vertically centered, shrunk to fit its width; optionally a colored span and each character's x range
void D2DPainter::DrawString(const std::wstring& s, const RectF& rc, const TextFont& font, Color color, TextAlign align,
                          std::vector<std::pair<float, float>>* charRanges, const TextSpan* span)
{
  const float size = font.size;
  float w = rc.right - rc.left, h = rc.bottom - rc.top;
  if (s.empty() || size < 1 || w < 1 || h < 1) return;

  IDWriteTextFormat* fmt = GetFormat(font.family, font.bold, font.italic);
  if (!fmt) return;

  IDWriteTextLayout* lay = nullptr;
  if (FAILED(_dw->CreateTextLayout(s.c_str(), (UINT32)s.size(), fmt, w, h, &lay))) return;

  DWRITE_TEXT_RANGE all = { 0, (UINT32)s.size() };
  lay->SetFontSize(size, all);
  DWRITE_TEXT_METRICS tm;
  lay->GetMetrics(&tm);
  if (tm.widthIncludingTrailingWhitespace > w)
    lay->SetFontSize(size * w / tm.widthIncludingTrailingWhitespace * 0.98f, all);

  lay->SetTextAlignment(align == TextAlign::Leading ? DWRITE_TEXT_ALIGNMENT_LEADING
                        : align == TextAlign::Trailing ? DWRITE_TEXT_ALIGNMENT_TRAILING : DWRITE_TEXT_ALIGNMENT_CENTER);
  lay->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
  _brush->SetColor(DC(color));
  if (span && span->len)
  {
    _spanBrush->SetColor(DC(span->color));
    lay->SetDrawingEffect(_spanBrush, { span->start, span->len });
  }

  _rt->DrawTextLayout(D2D1::Point2F(rc.left, rc.top), lay, _brush);
  if (charRanges)
  {
    // Horizontal extent of every character
    charRanges->clear();
    for (UINT32 i = 0; i < (UINT32)s.size(); i++)
    {
      FLOAT px, py;
      DWRITE_HIT_TEST_METRICS hm;
      lay->HitTestTextPosition(i, FALSE, &px, &py, &hm);
      charRanges->push_back({ rc.left + hm.left, rc.left + hm.left + hm.width });
    }
  }

  lay->Release();
}

// Width, line height and baseline of one line of text
TextMetrics D2DPainter::Measure(const std::wstring& s, const TextFont& font)
{
  TextMetrics r;
  IDWriteTextFormat* fmt = GetFormat(font.family, font.bold, font.italic);
  IDWriteTextLayout* lay = nullptr;
  if (!fmt || s.empty() || FAILED(_dw->CreateTextLayout(s.c_str(), (UINT32)s.size(), fmt, 100000.f, 1000.f, &lay))) return r;

  lay->SetFontSize(font.size, { 0, (UINT32)s.size() });
  DWRITE_TEXT_METRICS tm;
  DWRITE_LINE_METRICS lm;
  UINT32 lines = 0;
  lay->GetMetrics(&tm);
  if (SUCCEEDED(lay->GetLineMetrics(&lm, 1, &lines))) r = { tm.widthIncludingTrailingWhitespace, lm.height, lm.baseline };
  lay->Release();
  return r;
}
