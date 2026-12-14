#import "WatchCanvas.hpp"

#import <CoreText/CoreText.h>
#import <Foundation/Foundation.h>

#include <map>
#include <string>
#include <tuple>
#include <variant>

namespace watch
{
namespace
{
// Halo around labels as a share of the font size; the stroke is centered on the glyph outline.
CGFloat constexpr kHaloStrokePercent = 24;

// CGFloat is float on arm64_32 watches.
CGFloat Channel(cpu_render::ColorArgb color, int shift)
{
  return static_cast<CGFloat>(((color >> shift) & 0xFF) / 255.0);
}

CGColorRef CreateColor(cpu_render::ColorArgb color) CF_RETURNS_RETAINED
{
  CGFloat const components[] = {Channel(color, 16), Channel(color, 8), Channel(color, 0), Channel(color, 24)};
  static CGColorSpaceRef const space = CGColorSpaceCreateWithName(kCGColorSpaceSRGB);
  return CGColorCreate(space, components);
}

void SetStrokeColor(CGContextRef context, cpu_render::ColorArgb color)
{
  CGContextSetRGBStrokeColor(context, Channel(color, 16), Channel(color, 8), Channel(color, 0), Channel(color, 24));
}

void SetLineStyle(CGContextRef context, cpu_render::LineStyle const & style)
{
  SetStrokeColor(context, style.m_color);
  CGContextSetLineWidth(context, style.m_width);
  switch (style.m_cap)
  {
  case cpu_render::LineCap::Butt: CGContextSetLineCap(context, kCGLineCapButt); break;
  case cpu_render::LineCap::Round: CGContextSetLineCap(context, kCGLineCapRound); break;
  case cpu_render::LineCap::Square: CGContextSetLineCap(context, kCGLineCapSquare); break;
  }
  switch (style.m_join)
  {
  case cpu_render::LineJoin::Miter: CGContextSetLineJoin(context, kCGLineJoinMiter); break;
  case cpu_render::LineJoin::Round: CGContextSetLineJoin(context, kCGLineJoinRound); break;
  case cpu_render::LineJoin::Bevel: CGContextSetLineJoin(context, kCGLineJoinBevel); break;
  }
  if (style.m_dashes.empty())
  {
    CGContextSetLineDash(context, 0, nullptr, 0);
  }
  else
  {
    std::vector<CGFloat> const dashes(style.m_dashes.begin(), style.m_dashes.end());
    CGContextSetLineDash(context, 0, dashes.data(), dashes.size());
  }
}

void DrawArea(CGContextRef context, cpu_render::AreaPrimitive const & area)
{
  auto const & t = area.m_triangles;
  CGContextBeginPath(context);
  for (size_t i = 0; i + 2 < t.size(); i += 3)
  {
    CGContextMoveToPoint(context, t[i].x, t[i].y);
    CGContextAddLineToPoint(context, t[i + 1].x, t[i + 1].y);
    CGContextAddLineToPoint(context, t[i + 2].x, t[i + 2].y);
    CGContextClosePath(context);
  }
  SetFillColor(context, area.m_fillColor);
  CGContextFillPath(context);

  auto const & s = area.m_outlineSegments;
  if (s.empty())
    return;
  CGContextBeginPath(context);
  for (size_t i = 0; i + 1 < s.size(); i += 2)
  {
    CGContextMoveToPoint(context, s[i].x, s[i].y);
    CGContextAddLineToPoint(context, s[i + 1].x, s[i + 1].y);
  }
  SetLineStyle(context, area.m_outline);
  CGContextStrokePath(context);
}

void DrawPolyline(CGContextRef context, std::vector<m2::PointF> const & p, cpu_render::LineStyle const & style)
{
  CGContextBeginPath(context);
  CGContextMoveToPoint(context, p[0].x, p[0].y);
  for (size_t i = 1; i < p.size(); ++i)
    CGContextAddLineToPoint(context, p[i].x, p[i].y);
  SetLineStyle(context, style);
  CGContextStrokePath(context);
}

void DrawLine(CGContextRef context, cpu_render::LinePrimitive const & line)
{
  DrawPolyline(context, line.m_points, line.m_style);
}

CTFontRef GetFont(float size)
{
  static std::map<float, CTFontRef> fonts;
  auto & font = fonts[size];
  if (!font)
    font = CTFontCreateUIFontForLanguage(kCTFontUIFontSystem, size, nullptr);
  return font;
}

CTLineRef CreateLine(std::string const & text, cpu_render::TextStyle const & style, bool halo) CF_RETURNS_RETAINED
{
  NSString * string = @(text.c_str());
  CGColorRef const color = CreateColor(halo ? style.m_haloColor : style.m_color);
  NSMutableDictionary * attributes = [@{
    (id)kCTFontAttributeName: (__bridge id)GetFont(style.m_fontSize),
    (id)kCTForegroundColorAttributeName: (__bridge id)color,
  } mutableCopy];
  if (halo)
  {
    attributes[(id)kCTStrokeColorAttributeName] = (__bridge id)color;
    attributes[(id)kCTStrokeWidthAttributeName] = @(kHaloStrokePercent);
  }
  CGColorRelease(color);
  NSAttributedString * attributed = [[NSAttributedString alloc] initWithString:string ?: @"" attributes:attributes];
  return CTLineCreateWithAttributedString((__bridge CFAttributedStringRef)attributed);
}

// The labels of a frame are mostly those of the last one: their lines are laid out once, as libosmscout
// and Ezu cache their text layouts. Used from the render queue only.
CTLineRef GetLine(std::string const & text, cpu_render::TextStyle const & style, bool halo)
{
  using Key = std::tuple<std::string, float, cpu_render::ColorArgb, bool>;
  static std::map<Key, CTLineRef> lines;
  size_t constexpr kMaxLines = 1024;
  Key key{text, style.m_fontSize, halo ? style.m_haloColor : style.m_color, halo};
  if (auto const it = lines.find(key); it != lines.end())
    return it->second;
  if (lines.size() >= kMaxLines)
  {
    for (auto const & [k, line] : lines)
      CFRelease(line);
    lines.clear();
  }
  return lines.emplace(std::move(key), CreateLine(text, style, halo)).first->second;
}

void DrawText(CGContextRef context, cpu_render::PlacedText const & text)
{
  CTLineRef const line = GetLine(text.m_text, text.m_style, false /* halo */);
  CGFloat ascent = 0, descent = 0;
  double const width = CTLineGetTypographicBounds(line, &ascent, &descent, nullptr);

  CGContextSaveGState(context);
  CGContextTranslateCTM(context, text.m_center.x, text.m_center.y);
  CGContextRotateCTM(context, text.m_angle);
  // The context is flipped, glyphs are not.
  CGContextSetTextMatrix(context, CGAffineTransformMakeScale(1, -1));
  CGPoint const origin = CGPointMake(-width / 2, (ascent - descent) / 2);
  if (text.m_style.m_haloColor >> 24)
  {
    CTLineRef const halo = GetLine(text.m_text, text.m_style, true /* halo */);
    CGContextSetLineJoin(context, kCGLineJoinRound);
    CGContextSetTextPosition(context, origin.x, origin.y);
    CTLineDraw(halo, context);
  }
  CGContextSetTextPosition(context, origin.x, origin.y);
  CTLineDraw(line, context);
  CGContextRestoreGState(context);
}
}  // namespace

CGContextRef CreateFlippedContext(size_t widthPx, size_t heightPx)
{
  static CGColorSpaceRef const space = CGColorSpaceCreateWithName(kCGColorSpaceSRGB);
  CGContextRef const context =
      CGBitmapContextCreate(nullptr, widthPx, heightPx, 8, 0, space,
                            kCGImageAlphaNoneSkipFirst | static_cast<uint32_t>(kCGBitmapByteOrder32Little));
  CGContextTranslateCTM(context, 0, heightPx);
  CGContextScaleCTM(context, 1, -1);
  return context;
}

void SetFillColor(CGContextRef context, cpu_render::ColorArgb color)
{
  CGContextSetRGBFillColor(context, Channel(color, 16), Channel(color, 8), Channel(color, 0), Channel(color, 24));
}

// Scaled over the whole tile, smoothly: the shading has a pixel per several tile pixels.
void DrawShade(CGContextRef context, cpu_render::ShadePrimitive const & shade, uint32_t tileSizePx)
{
  CGColorSpaceRef const space = CGColorSpaceCreateDeviceRGB();
  CFDataRef const data = CFDataCreate(nullptr, shade.m_rgba.data(), static_cast<CFIndex>(shade.m_rgba.size()));
  CGDataProviderRef const provider = CGDataProviderCreateWithCFData(data);
  CGImageRef const image =
      CGImageCreate(shade.m_width, shade.m_height, 8, 32, shade.m_width * 4, space,
                    kCGImageAlphaPremultipliedLast | static_cast<uint32_t>(kCGBitmapByteOrderDefault), provider,
                    nullptr, true /* shouldInterpolate */, kCGRenderingIntentDefault);
  CGContextSaveGState(context);
  // The tile context is flipped; images are drawn with their first row at the top otherwise.
  CGContextTranslateCTM(context, 0, tileSizePx);
  CGContextScaleCTM(context, 1, -1);
  CGContextSetInterpolationQuality(context, kCGInterpolationHigh);
  CGContextDrawImage(context, CGRectMake(0, 0, tileSizePx, tileSizePx), image);
  CGContextRestoreGState(context);
  CGImageRelease(image);
  CGDataProviderRelease(provider);
  CFRelease(data);
  CGColorSpaceRelease(space);
}

CGImageRef CreateTileImage(cpu_render::DisplayList const & list)
{
  CGContextRef const context = CreateFlippedContext(list.m_tileSizePx, list.m_tileSizePx);
  SetFillColor(context, list.m_backgroundColor);
  CGContextFillRect(context, CGRectMake(0, 0, list.m_tileSizePx, list.m_tileSizePx));
  for (auto const & primitive : list.m_geometry)
    if (auto const * area = std::get_if<cpu_render::AreaPrimitive>(&primitive))
      DrawArea(context, *area);
    else if (auto const * line = std::get_if<cpu_render::LinePrimitive>(&primitive))
      DrawLine(context, *line);
    else
      DrawShade(context, std::get<cpu_render::ShadePrimitive>(primitive), list.m_tileSizePx);
  CGImageRef const image = CGBitmapContextCreateImage(context);
  CGContextRelease(context);
  return image;
}

m2::PointF CoreTextMeasurer::Measure(std::string const & text, float fontSize) const
{
  auto const key = std::make_pair(text, fontSize);
  if (auto const it = m_cache.find(key); it != m_cache.end())
    return it->second;
  if (m_cache.size() > 4096)
    m_cache.clear();

  cpu_render::TextStyle style;
  style.m_fontSize = fontSize;
  CTLineRef const line = CreateLine(text, style, false /* halo */);
  CGFloat ascent = 0, descent = 0;
  double const width = CTLineGetTypographicBounds(line, &ascent, &descent, nullptr);
  CFRelease(line);
  m2::PointF const size(static_cast<float>(width), static_cast<float>(ascent + descent));
  m_cache.emplace(key, size);
  return size;
}

SymbolImages::SymbolImages(CGImageRef atlas, cpu_render::SymbolAtlas const & rects)
  : m_atlas(CGImageRetain(atlas))
  , m_rects(rects)
{}

SymbolImages::~SymbolImages()
{
  for (auto const & [name, image] : m_images)
    CGImageRelease(image);
  CGImageRelease(m_atlas);
}

CGImageRef SymbolImages::Get(std::string const & name)
{
  auto & image = m_images[name];
  if (!image && m_atlas)
  {
    if (auto const * rect = m_rects.Find(name))
    {
      CGRect const crop = CGRectMake(rect->minX(), rect->minY(), rect->SizeX(), rect->SizeY());
      image = CGImageCreateWithImageInRect(m_atlas, crop);
    }
  }
  return image;
}

void DrawOverlays(CGContextRef context, cpu_render::PlacedOverlays const & overlays, SymbolImages & symbols)
{
  CGContextSetInterpolationQuality(context, kCGInterpolationHigh);
  for (auto const & symbol : overlays.m_symbols)
  {
    CGImageRef const image = symbols.Get(symbol.m_name);
    if (!image)
      continue;
    auto const & r = symbol.m_rect;
    // Images are drawn bottom up: flip them back.
    CGContextSaveGState(context);
    CGContextTranslateCTM(context, r.minX(), r.maxY());
    CGContextScaleCTM(context, 1, -1);
    CGContextDrawImage(context, CGRectMake(0, 0, r.SizeX(), r.SizeY()), image);
    CGContextRestoreGState(context);
  }
  for (auto const & text : overlays.m_texts)
    DrawText(context, text);
}

// A heart of about `r` from its center to the sides and the tip, as the heart of the save button: two lobes
// on top, the tip down.
void AddHeart(CGContextRef context, m2::PointF const & c, CGFloat r)
{
  CGFloat const lobe = r / 2;
  CGFloat const lobeY = c.y - r * 0.2;
  CGContextBeginPath(context);
  CGContextMoveToPoint(context, c.x, c.y + r * 0.9);
  CGContextAddCurveToPoint(context, c.x - r * 0.15, c.y + r * 0.55, c.x - r, c.y + r * 0.25, c.x - r, lobeY);
  // Each lobe over its top, from its left to its right, in steps short enough to look round at this size.
  int constexpr kSteps = 10;
  for (CGFloat const lobeX : {c.x - lobe, c.x + lobe})
  {
    for (int i = 1; i <= kSteps; ++i)
    {
      CGFloat const angle = M_PI + M_PI * i / kSteps;
      CGContextAddLineToPoint(context, lobeX + lobe * cos(angle), lobeY + lobe * sin(angle));
    }
  }
  CGContextAddCurveToPoint(context, c.x + r, c.y + r * 0.25, c.x + r * 0.15, c.y + r * 0.55, c.x, c.y + r * 0.9);
  CGContextClosePath(context);
}

void DrawUserFrame(CGContextRef context, wearable::UserFrame const & frame)
{
  for (auto const & area : frame.m_areas)
  {
    CGContextBeginPath(context);
    for (auto const & ring : area.m_rings)
    {
      CGContextMoveToPoint(context, ring.front().x, ring.front().y);
      for (size_t i = 1; i < ring.size(); ++i)
        CGContextAddLineToPoint(context, ring[i].x, ring[i].y);
      CGContextClosePath(context);
    }
    CGPathRef const path = CGContextCopyPath(context);
    SetFillColor(context, area.m_fillColor);
    CGContextEOFillPath(context);
    CGContextAddPath(context, path);
    CGPathRelease(path);
    // An area without an outline: its path is not stroked.
    if (area.m_outline.m_width > 0)
    {
      SetLineStyle(context, area.m_outline);
      CGContextStrokePath(context);
    }
    else
    {
      CGContextBeginPath(context);
    }
  }
  for (auto const & line : frame.m_lines)
    DrawPolyline(context, line.m_points, line.m_style);
  for (auto const & mark : frame.m_marks)
  {
    auto const circle = [&](CGFloat r) { return CGRectMake(mark.m_center.x - r, mark.m_center.y - r, 2 * r, 2 * r); };
    switch (mark.m_shape)
    {
    case wearable::MarkShape::Dot:
    case wearable::MarkShape::Heart:
    {
      // As Google's places: a disc in the color with a white rim over a soft shadow, a white sign inside.
      CGContextSaveGState(context);
      CGColorRef const shadow = CGColorCreateSRGB(0, 0, 0, 0.45);
      CGContextSetShadowWithColor(context, CGSizeMake(0, -0.8 * mark.m_outlineWidth), 2 * mark.m_outlineWidth, shadow);
      CGColorRelease(shadow);
      SetFillColor(context, mark.m_outlineColor);
      CGContextFillEllipseInRect(context, circle(mark.m_radius + mark.m_outlineWidth));
      CGContextRestoreGState(context);
      SetFillColor(context, mark.m_color);
      CGContextFillEllipseInRect(context, circle(mark.m_radius));
      SetFillColor(context, mark.m_outlineColor);
      if (mark.m_shape == wearable::MarkShape::Heart)
      {
        AddHeart(context, m2::PointF(mark.m_center.x, mark.m_center.y - 0.03f * mark.m_radius), 0.56f * mark.m_radius);
        CGContextFillPath(context);
      }
      else
      {
        CGContextFillEllipseInRect(context, circle(0.32f * mark.m_radius));
      }
      break;
    }
    case wearable::MarkShape::Halo:
      SetFillColor(context, mark.m_color);
      CGContextFillEllipseInRect(context, circle(mark.m_radius));
      SetStrokeColor(context, mark.m_outlineColor);
      CGContextSetLineWidth(context, mark.m_outlineWidth);
      CGContextStrokeEllipseInRect(context, circle(mark.m_radius - mark.m_outlineWidth / 2));
      break;
    }
  }
}
}  // namespace watch
