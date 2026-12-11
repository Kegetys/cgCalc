// Painter on Cairo with Pango text (Linux)
#pragma once
#include <cairo.h>
#include <pango/pangocairo.h>
#include <map>
#include <string>
#include <vector>
#include "../desktop/Painter.h"

class CairoPainter final : public Painter
{
public:
  CairoPainter();
  ~CairoPainter();
  CairoPainter(const CairoPainter&) = delete;
  CairoPainter& operator=(const CairoPainter&) = delete;

  // The context drawn to (or none); measuring works without one
  void SetContext(cairo_t* cr) { _cr = cr; }

  // Fast drawing (while the window is resized): no antialiasing on shapes, grayscale text
  void SetFast(bool fast);

  // Fonts are cached; this drops them (e.g. the settings changed)
  void ClearCaches();

  TextMetrics Measure(const std::wstring& s, const TextFont& font) override;
  void Clear(Color c) override;
  void FillRect(const RectF& r, const Paint& p) override;
  void FillRoundedRect(const RectF& r, float rx, float ry, const Paint& p) override;
  void StrokeRoundedRect(const RectF& r, float rx, float ry, const Paint& p, float width) override;
  void DrawLine(PointF a, PointF b, Color c, float width) override;
  void FillPath(const Path& path, const Paint& p) override;
  void PushClip(const RectF& r) override;
  void PopClip() override;
  void DrawString(const std::wstring& s, const RectF& rc, const TextFont& font, Color color, TextAlign align,
                  std::vector<std::pair<float, float>>* charRanges = nullptr, const TextSpan* span = nullptr) override;

  // UTF-8 of a wide string; offsets (optional) gets the byte offset of every character, and one past the end
  static std::string Utf8(const std::wstring& s, std::vector<int>* offsets = nullptr);
  static std::wstring Wide(const std::string& s);

private:
  cairo_t* _cr = nullptr;
  PangoContext* _pango = nullptr;
  PangoLayout* _layout = nullptr;
  bool _fast = false;
  std::map<std::wstring, PangoFontDescription*> _fonts;

  PangoFontDescription* GetFont(const TextFont& font);
  void SetText(const std::string& utf8, const TextFont& font, float size);
  void SetSource(const Paint& p);
  void RoundedRectPath(const RectF& r, float rx, float ry);
};
