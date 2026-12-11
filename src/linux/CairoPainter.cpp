#include "CairoPainter.h"
#include <cmath>
#include <algorithm>

static const double kPi = 3.14159265358979323846;

CairoPainter::CairoPainter()
{
  _pango = pango_font_map_create_context(pango_cairo_font_map_get_default());
  pango_cairo_context_set_resolution(_pango, 96);
  SetFast(false);
  _layout = pango_layout_new(_pango);
}

CairoPainter::~CairoPainter()
{
  ClearCaches();
  if (_layout) g_object_unref(_layout);
  if (_pango) g_object_unref(_pango);
}

// Text: grayscale antialiasing, fractional metrics (as DirectWrite measures), light hinting
void CairoPainter::SetFast(bool fast)
{
  _fast = fast;
  cairo_font_options_t* fo = cairo_font_options_create();
  cairo_font_options_set_antialias(fo, CAIRO_ANTIALIAS_GRAY);
  cairo_font_options_set_hint_style(fo, fast ? CAIRO_HINT_STYLE_NONE : CAIRO_HINT_STYLE_SLIGHT);
  cairo_font_options_set_hint_metrics(fo, CAIRO_HINT_METRICS_OFF);
  pango_cairo_context_set_font_options(_pango, fo);
  cairo_font_options_destroy(fo);
  if (_layout) pango_layout_context_changed(_layout);
}

void CairoPainter::ClearCaches()
{
  for (auto& f : _fonts) pango_font_description_free(f.second);
  _fonts.clear();
}

// ---------------------------------------------------------------------------
// Text encoding (wchar_t is UTF-32 here)
// ---------------------------------------------------------------------------

std::string CairoPainter::Utf8(const std::wstring& s, std::vector<int>* offsets)
{
  std::string r;
  r.reserve(s.size());
  if (offsets) offsets->clear();
  for (wchar_t wc : s)
  {
    if (offsets) offsets->push_back((int)r.size());
    uint32_t c = (uint32_t)wc;
    if (c > 0x10FFFF || (c >= 0xD800 && c <= 0xDFFF)) c = 0xFFFD;
    if (c < 0x80) r += (char)c;
    else if (c < 0x800) { r += (char)(0xC0 | (c >> 6)); r += (char)(0x80 | (c & 63)); }
    else if (c < 0x10000) { r += (char)(0xE0 | (c >> 12)); r += (char)(0x80 | ((c >> 6) & 63)); r += (char)(0x80 | (c & 63)); }
    else
    {
      r += (char)(0xF0 | (c >> 18)); r += (char)(0x80 | ((c >> 12) & 63));
      r += (char)(0x80 | ((c >> 6) & 63)); r += (char)(0x80 | (c & 63));
    }
  }

  if (offsets) offsets->push_back((int)r.size());
  return r;
}

std::wstring CairoPainter::Wide(const std::string& s)
{
  std::wstring r;
  for (size_t i = 0; i < s.size(); )
  {
    const unsigned char c = (unsigned char)s[i];
    uint32_t cp;
    int n;
    if (c < 0x80) { cp = c; n = 1; }
    else if ((c & 0xE0) == 0xC0) { cp = c & 0x1F; n = 2; }
    else if ((c & 0xF0) == 0xE0) { cp = c & 0x0F; n = 3; }
    else if ((c & 0xF8) == 0xF0) { cp = c & 0x07; n = 4; }
    else { r += L'�'; i++; continue; }

    if (i + n > s.size()) { r += L'�'; break; }
    bool ok = true;
    for (int k = 1; k < n; k++)
    {
      const unsigned char cc = (unsigned char)s[i + k];
      if ((cc & 0xC0) != 0x80) { ok = false; break; }
      cp = (cp << 6) | (cc & 0x3F);
    }

    if (!ok) { r += L'�'; i++; continue; }
    r += (wchar_t)cp;
    i += n;
  }

  return r;
}

// ---------------------------------------------------------------------------
// Shapes
// ---------------------------------------------------------------------------

static void SetColor(cairo_t* cr, Color c) { cairo_set_source_rgba(cr, c.r, c.g, c.b, c.a); }

// The source for a Paint: a color, or a gradient that keeps its end colors past its ends
void CairoPainter::SetSource(const Paint& p)
{
  if (p.kind == Paint::Solid) { SetColor(_cr, p.color); return; }

  cairo_pattern_t* pat;
  if (p.kind == Paint::Linear) pat = cairo_pattern_create_linear(p.p0.x, p.p0.y, p.p1.x, p.p1.y);
  else
  {
    // A unit circle, mapped to the ellipse
    pat = cairo_pattern_create_radial(0, 0, 0, 0, 0, 1);
    const double rx = std::max(p.rx, 0.001f), ry = std::max(p.ry, 0.001f);
    cairo_matrix_t m;
    cairo_matrix_init(&m, 1 / rx, 0, 0, 1 / ry, -p.p0.x / rx, -p.p0.y / ry);
    cairo_pattern_set_matrix(pat, &m);
  }

  for (const GradientStop& s : p.stops)
    cairo_pattern_add_color_stop_rgba(pat, s.pos, s.color.r, s.color.g, s.color.b, s.color.a);
  cairo_pattern_set_extend(pat, CAIRO_EXTEND_PAD);
  cairo_set_source(_cr, pat);
  cairo_pattern_destroy(pat);
}

void CairoPainter::Clear(Color c)
{
  cairo_save(_cr);
  cairo_set_operator(_cr, CAIRO_OPERATOR_SOURCE);
  SetColor(_cr, c);
  cairo_paint(_cr);
  cairo_restore(_cr);
}

void CairoPainter::FillRect(const RectF& r, const Paint& p)
{
  cairo_new_path(_cr);
  cairo_rectangle(_cr, r.left, r.top, r.right - r.left, r.bottom - r.top);
  SetSource(p);
  cairo_fill(_cr);
}

// A rectangle with elliptical corners
void CairoPainter::RoundedRectPath(const RectF& r, float rx, float ry)
{
  const double w = r.right - r.left, h = r.bottom - r.top;
  rx = (float)std::min<double>(rx, w / 2);
  ry = (float)std::min<double>(ry, h / 2);
  cairo_new_path(_cr);
  if (rx <= 0 || ry <= 0) { cairo_rectangle(_cr, r.left, r.top, w, h); return; }

  auto corner = [&](double cx, double cy, double a0, double a1)
  {
    cairo_save(_cr);
    cairo_translate(_cr, cx, cy);
    cairo_scale(_cr, rx, ry);
    cairo_arc(_cr, 0, 0, 1, a0, a1);
    cairo_restore(_cr);
  };

  corner(r.right - rx, r.top + ry, -kPi / 2, 0);
  corner(r.right - rx, r.bottom - ry, 0, kPi / 2);
  corner(r.left + rx, r.bottom - ry, kPi / 2, kPi);
  corner(r.left + rx, r.top + ry, kPi, 3 * kPi / 2);
  cairo_close_path(_cr);
}

void CairoPainter::FillRoundedRect(const RectF& r, float rx, float ry, const Paint& p)
{
  RoundedRectPath(r, rx, ry);
  SetSource(p);
  cairo_fill(_cr);
}

void CairoPainter::StrokeRoundedRect(const RectF& r, float rx, float ry, const Paint& p, float width)
{
  RoundedRectPath(r, rx, ry);
  SetSource(p);
  cairo_set_line_width(_cr, width);
  cairo_stroke(_cr);
}

void CairoPainter::DrawLine(PointF a, PointF b, Color c, float width)
{
  cairo_new_path(_cr);
  cairo_move_to(_cr, a.x, a.y);
  cairo_line_to(_cr, b.x, b.y);
  SetColor(_cr, c);
  cairo_set_line_width(_cr, width);
  cairo_set_line_cap(_cr, CAIRO_LINE_CAP_BUTT);
  cairo_stroke(_cr);
}

// The smaller elliptical arc (axis-aligned) from the current point to 'to' (SVG's endpoint to
// center conversion). Clockwise on screen (y down) is cairo's positive direction.
static void ArcTo(cairo_t* cr, PointF from, const Path::Seg& s)
{
  double rx = std::fabs(s.rx), ry = std::fabs(s.ry);
  const double x1 = from.x, y1 = from.y, x2 = s.to.x, y2 = s.to.y;
  if (rx < 1e-6 || ry < 1e-6 || (x1 == x2 && y1 == y2)) { cairo_line_to(cr, x2, y2); return; }

  const double xp = (x1 - x2) / 2, yp = (y1 - y2) / 2;
  const double lambda = xp * xp / (rx * rx) + yp * yp / (ry * ry);
  if (lambda > 1) { rx *= std::sqrt(lambda); ry *= std::sqrt(lambda); }

  const double num = rx * rx * ry * ry - rx * rx * yp * yp - ry * ry * xp * xp;
  const double den = rx * rx * yp * yp + ry * ry * xp * xp;
  double coef = den > 0 ? std::sqrt(std::max(0.0, num / den)) : 0;
  if (!s.clockwise) coef = -coef;    // (small arc: the sign is + when large-arc != sweep)
  const double cxp = coef * rx * yp / ry, cyp = -coef * ry * xp / rx;
  const double cx = cxp + (x1 + x2) / 2, cy = cyp + (y1 + y2) / 2;
  const double t1 = std::atan2((yp - cyp) / ry, (xp - cxp) / rx);
  const double t2 = std::atan2((-yp - cyp) / ry, (-xp - cxp) / rx);

  cairo_save(cr);
  cairo_translate(cr, cx, cy);
  cairo_scale(cr, rx, ry);
  if (s.clockwise) cairo_arc(cr, 0, 0, 1, t1, t2);
  else cairo_arc_negative(cr, 0, 0, 1, t1, t2);
  cairo_restore(cr);
}

void CairoPainter::FillPath(const Path& path, const Paint& p)
{
  cairo_new_path(_cr);
  cairo_move_to(_cr, path.start.x, path.start.y);
  PointF cur = path.start;
  for (const Path::Seg& s : path.segs)
  {
    if (s.arc) ArcTo(_cr, cur, s);
    else cairo_line_to(_cr, s.to.x, s.to.y);
    cur = s.to;
  }

  cairo_close_path(_cr);
  SetSource(p);
  cairo_fill(_cr);
}

void CairoPainter::PushClip(const RectF& r)
{
  cairo_save(_cr);
  cairo_new_path(_cr);
  cairo_rectangle(_cr, r.left, r.top, r.right - r.left, r.bottom - r.top);
  cairo_set_antialias(_cr, CAIRO_ANTIALIAS_NONE);
  cairo_clip(_cr);
  cairo_set_antialias(_cr, _fast ? CAIRO_ANTIALIAS_NONE : CAIRO_ANTIALIAS_DEFAULT);
}

void CairoPainter::PopClip() { cairo_restore(_cr); }

// ---------------------------------------------------------------------------
// Text
// ---------------------------------------------------------------------------

// Cached font description per family / weight / style (the size is set per text). Families that
// Linux rarely has get look-alikes first; fontconfig falls back to the default otherwise.
PangoFontDescription* CairoPainter::GetFont(const TextFont& font)
{
  std::wstring key = font.family + (font.bold ? L"|b" : L"|n") + (font.italic ? L"i" : L"");
  auto it = _fonts.find(key);
  if (it != _fonts.end()) return it->second;

  std::string family = Utf8(font.family);
  if (font.family == L"Segoe UI") family += ",Noto Sans,Open Sans,Ubuntu,Cantarell,DejaVu Sans";
  else if (font.family == L"Consolas" || font.family == L"Cascadia Mono" || font.family == L"Cascadia Code")
    family += ",DejaVu Sans Mono,Noto Sans Mono,Liberation Mono,monospace";
  family += ",sans-serif";

  PangoFontDescription* d = pango_font_description_new();
  pango_font_description_set_family(d, family.c_str());
  pango_font_description_set_weight(d, font.bold ? PANGO_WEIGHT_SEMIBOLD : PANGO_WEIGHT_NORMAL);
  pango_font_description_set_style(d, font.italic ? PANGO_STYLE_ITALIC : PANGO_STYLE_NORMAL);
  _fonts[key] = d;
  return d;
}

// The layout set to a text, font and size (in pixels), no attributes
void CairoPainter::SetText(const std::string& utf8, const TextFont& font, float size)
{
  // Fast drawing (resizing): sizes in 4 % steps, rounded down. Every new size has to rasterize all its
  // glyphs, which was most of a frame's time; with steps the sizes repeat and their glyphs come from
  // the cache. (The text is up to 4 % smaller until the resize ends.)
  if (_fast)
  {
    static const double kStep = std::log(1.04);
    size = (float)std::exp(std::floor(std::log(std::max(1.0, (double)size)) / kStep) * kStep);
  }
  PangoFontDescription* d = GetFont(font);
  pango_font_description_set_absolute_size(d, std::max(1.0, (double)size) * PANGO_SCALE);
  pango_layout_set_font_description(_layout, d);
  pango_layout_set_attributes(_layout, nullptr);
  pango_layout_set_alignment(_layout, PANGO_ALIGN_LEFT);
  pango_layout_set_text(_layout, utf8.c_str(), (int)utf8.size());
}

// Text in rc, vertically centered, shrunk to fit its width; optionally a colored span and each character's x range
void CairoPainter::DrawString(const std::wstring& s, const RectF& rc, const TextFont& font, Color color, TextAlign align,
                              std::vector<std::pair<float, float>>* charRanges, const TextSpan* span)
{
  float size = font.size;
  const float w = rc.right - rc.left, h = rc.bottom - rc.top;
  if (s.empty() || size < 1 || w < 1 || h < 1 || !_cr) return;

  std::vector<int> offsets;
  const std::string text = Utf8(s, &offsets);
  SetText(text, font, size);

  PangoRectangle ink, logical;
  pango_layout_get_extents(_layout, &ink, &logical);
  float tw = (float)logical.width / PANGO_SCALE;
  if (tw > w)
  {
    size = size * w / tw * 0.98f;
    SetText(text, font, size);
    pango_layout_get_extents(_layout, &ink, &logical);
    tw = (float)logical.width / PANGO_SCALE;
  }

  // Lines aligned to each other; the whole block placed in rc (DirectWrite does the same per line)
  pango_layout_set_alignment(_layout, align == TextAlign::Leading ? PANGO_ALIGN_LEFT
                             : align == TextAlign::Trailing ? PANGO_ALIGN_RIGHT : PANGO_ALIGN_CENTER);
  const float th = (float)logical.height / PANGO_SCALE;
  const float lx = (float)logical.x / PANGO_SCALE;
  float x = align == TextAlign::Leading ? rc.left : align == TextAlign::Trailing ? rc.right - tw : rc.left + (w - tw) / 2;
  x -= lx;
  const float y = rc.top + (h - th) / 2 - (float)logical.y / PANGO_SCALE;

  if (span && span->len && span->start < s.size())
  {
    const uint32_t end = std::min<uint32_t>(span->start + span->len, (uint32_t)s.size());
    PangoAttrList* attrs = pango_attr_list_new();
    auto c16 = [](float v) { return (guint16)std::lround(std::clamp(v, 0.f, 1.f) * 65535); };
    PangoAttribute* fg = pango_attr_foreground_new(c16(span->color.r), c16(span->color.g), c16(span->color.b));
    PangoAttribute* fa = pango_attr_foreground_alpha_new(std::max<guint16>(1, c16(span->color.a)));
    for (PangoAttribute* a : { fg, fa })
    {
      a->start_index = (guint)offsets[span->start];
      a->end_index = (guint)offsets[end];
      pango_attr_list_insert(attrs, a);
    }

    pango_layout_set_attributes(_layout, attrs);
    pango_attr_list_unref(attrs);
  }

  SetColor(_cr, color);
  cairo_move_to(_cr, x, y);
  pango_cairo_show_layout(_cr, _layout);

  if (charRanges)
  {
    // Horizontal extent of every character
    charRanges->clear();
    for (size_t i = 0; i < s.size(); i++)
    {
      PangoRectangle pos;
      pango_layout_index_to_pos(_layout, offsets[i], &pos);
      float a = x + (float)pos.x / PANGO_SCALE, b = a + (float)pos.width / PANGO_SCALE;
      if (b < a) std::swap(a, b);
      charRanges->push_back({ a, b });
    }
  }
}

// Width, line height and baseline of one line of text
TextMetrics CairoPainter::Measure(const std::wstring& s, const TextFont& font)
{
  TextMetrics r;
  if (s.empty()) return r;

  SetText(Utf8(s), font, font.size);
  PangoRectangle logical;
  pango_layout_get_extents(_layout, nullptr, &logical);
  r.width = (float)logical.width / PANGO_SCALE;
  r.height = (float)logical.height / PANGO_SCALE;
  r.baseline = (float)pango_layout_get_baseline(_layout) / PANGO_SCALE;
  return r;
}
