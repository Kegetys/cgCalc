// Painter on a Direct2D 1.1 device context with DirectWrite text
#pragma once
#include <d2d1_1.h>
#include <dwrite.h>
#include <map>
#include <vector>
#include "../desktop/Painter.h"

class D2DPainter final : public Painter
{
public:
  void Init(ID2D1Factory1* factory, IDWriteFactory* writeFactory) { _d2d = factory; _dw = writeFactory; }

  // A new device context (or none): makes / releases the brushes and the cached gradients
  void SetContext(ID2D1DeviceContext* _rt);

  // Fonts and gradients are cached; this drops them (e.g. the settings changed)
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

private:
  ID2D1Factory1* _d2d = nullptr;
  IDWriteFactory* _dw = nullptr;
  ID2D1DeviceContext* _rt = nullptr;
  ID2D1SolidColorBrush* _brush = nullptr;
  ID2D1SolidColorBrush* _spanBrush = nullptr;
  std::map<std::wstring, IDWriteTextFormat*> _formats;

  // Gradient stop collections are slow to make (each one is a small texture): they are kept, by
  // their stops, until the device context goes. A frame uses a few dozen (one or two per key style).
  std::map<std::vector<float>, ID2D1GradientStopCollection*> _gradients;

  IDWriteTextFormat* GetFormat(const std::wstring& font, bool bold, bool italic);
  void ClearGradients();

  // A brush for p (the solid brush, or a new gradient brush: released with ReleaseBrush)
  ID2D1Brush* GetBrush(const Paint& p);
  void ReleaseBrush(ID2D1Brush* b) { if (b && b != _brush) b->Release(); }
};
