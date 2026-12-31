#import "WatchCanvas.hpp"

#import <CoreText/CoreText.h>
#import <Foundation/Foundation.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <string>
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
    CGContextSetLineDash(context, style.m_dashPhase, dashes.data(), dashes.size());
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

// The lines are drawn opaque, then what was under them is mixed in: the same as a transparency layer of CoreGraphics,
// which takes ten times longer, half of a simple tile's lines.
void DrawLineLayer(CGContextRef tile, cpu_render::LineLayerPrimitive const & layer)
{
  auto const & r = layer.m_rect;
  size_t constexpr kPixelBytes = 4;
  size_t const rowBytes = CGBitmapContextGetBytesPerRow(tile);
  size_t const left = static_cast<size_t>(std::max(0.0f, std::floor(r.minX())));
  size_t const top = static_cast<size_t>(std::max(0.0f, std::floor(r.minY())));
  size_t const right = std::min(static_cast<size_t>(std::ceil(r.maxX())), CGBitmapContextGetWidth(tile));
  size_t const bottom = std::min(static_cast<size_t>(std::ceil(r.maxY())), CGBitmapContextGetHeight(tile));
  if (left >= right || top >= bottom)
    return;

  CGContextFlush(tile);
  uint8_t * const pixels = static_cast<uint8_t *>(CGBitmapContextGetData(tile)) + top * rowBytes;
  // Kept: a tile's worth of new memory costs more than the copy. Tiles are drawn on one queue.
  static std::vector<uint8_t> under;
  under.assign(pixels, pixels + (bottom - top) * rowBytes);
  for (auto const & line : layer.m_lines)
    DrawLine(tile, line);
  CGContextFlush(tile);

  // Of 256, so that 16 bits are enough and the loop is vectorized; equal pixels stay as they are.
  uint16_t const alpha = static_cast<uint16_t>(std::lround(layer.m_opacity * 256));
  for (size_t y = 0; y < bottom - top; ++y)
  {
    uint8_t * const to = pixels + y * rowBytes;
    uint8_t const * const from = under.data() + y * rowBytes;
    for (size_t x = left * kPixelBytes; x < right * kPixelBytes; ++x)
      to[x] = static_cast<uint8_t>(static_cast<uint16_t>(to[x] * alpha + from[x] * (256 - alpha) + 128) >> 8);
  }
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

// The width, the ascent and the descent.
std::array<double, 3> GetBounds(CTLineRef line)
{
  CGFloat ascent = 0, descent = 0;
  double const width = CTLineGetTypographicBounds(line, &ascent, &descent, nullptr);
  return {width, ascent, descent};
}

// The halo goes out of the glyphs by half of its stroke; a pixel for smooth edges.
double GetHaloReach(cpu_render::TextStyle const & style)
{
  return style.m_fontSize * kHaloStrokePercent / 200 + 1;
}

void DrawLineOfText(CGContextRef context, CTLineRef line, CGPoint const & origin)
{
  CGContextSetTextPosition(context, origin.x, origin.y);
  CTLineDraw(line, context);
}
}  // namespace

CGContextRef CreateFlippedContext(size_t widthPx, size_t heightPx, bool isOpaque)
{
  static CGColorSpaceRef const space = CGColorSpaceCreateWithName(kCGColorSpaceSRGB);
  uint32_t const alpha = isOpaque ? kCGImageAlphaNoneSkipFirst : kCGImageAlphaPremultipliedFirst;
  CGContextRef const context = CGBitmapContextCreate(nullptr, widthPx, heightPx, 8, 0, space,
                                                     alpha | static_cast<uint32_t>(kCGBitmapByteOrder32Little));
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
    else if (auto const * layer = std::get_if<cpu_render::LineLayerPrimitive>(&primitive))
      DrawLineLayer(context, *layer);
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
  auto const [width, ascent, descent] = GetBounds(line);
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

CGImageRef LabelImages::GetText(cpu_render::PlacedText const & text)
{
  return Get(text, {} /* capsuleSize */, 0 /* fill */, 0 /* edge */);
}

CGImageRef LabelImages::GetCapsule(cpu_render::PlacedCapsule const & capsule)
{
  m2::PointF const size(static_cast<float>(capsule.m_rect.SizeX()), static_cast<float>(capsule.m_rect.SizeY()));
  return Get(capsule.m_text, size, capsule.m_fillColor, capsule.m_edgeColor);
}

void LabelImages::Clear()
{
  for (auto const & [key, image] : m_images)
    CGImageRelease(image);
  m_images.clear();
}

CGImageRef LabelImages::CreateBent(cpu_render::PlacedText const & text)
{
  auto const & style = text.m_style;
  double halfWidth = 0, halfHeight = 0;
  for (auto const & letter : text.m_letters)
  {
    // Turned in any way, a letter is within its width and the height of a line from its middle.
    double const reach = (letter.m_width + style.m_fontSize * 1.3) / 2 + GetHaloReach(style);
    halfWidth = std::max(halfWidth, std::abs(letter.m_offset.x) + reach);
    halfHeight = std::max(halfHeight, std::abs(letter.m_offset.y) + reach);
  }
  auto const widthPx = 2 * static_cast<size_t>(std::ceil(halfWidth));
  auto const heightPx = 2 * static_cast<size_t>(std::ceil(halfHeight));
  CGContextRef const context = CreateFlippedContext(widthPx, heightPx, false /* isOpaque */);
  CGContextSetTextMatrix(context, CGAffineTransformMakeScale(1, -1));
  CGContextSetLineJoin(context, kCGLineJoinRound);
  auto const draw = [&](bool halo)
  {
    for (auto const & letter : text.m_letters)
    {
      CTLineRef const line = CreateLine(letter.m_text, style, halo);
      auto const [width, ascent, descent] = GetBounds(line);
      CGContextSaveGState(context);
      CGContextTranslateCTM(context, widthPx / 2.0 + letter.m_offset.x, heightPx / 2.0 + letter.m_offset.y);
      CGContextRotateCTM(context, letter.m_angle);
      DrawLineOfText(context, line, CGPointMake(-width / 2, (ascent - descent) / 2));
      CGContextRestoreGState(context);
      CFRelease(line);
    }
  };
  // All the halos first: that of a letter doesn't cover the one before it.
  if (style.m_haloColor >> 24)
    draw(true /* halo */);
  draw(false /* halo */);
  CGImageRef const image = CGBitmapContextCreateImage(context);
  CGContextRelease(context);
  return image;
}

CGImageRef LabelImages::Get(cpu_render::PlacedText const & text, m2::PointF const & capsuleSize,
                            cpu_render::ColorArgb fill, cpu_render::ColorArgb edge)
{
  // About 2 MB; those of the frame on the screen are held by it.
  size_t constexpr kMaxImages = 256;
  auto const & style = text.m_style;
  Key key{text.m_text, style.m_fontSize, style.m_color, style.m_haloColor, fill, edge, text.m_bend};
  if (auto const it = m_images.find(key); it != m_images.end())
    return it->second;
  if (m_images.size() >= kMaxImages)
    Clear();
  if (!text.m_letters.empty())
    return m_images.emplace(std::move(key), CreateBent(text)).first->second;

  CTLineRef const line = CreateLine(text.m_text, style, false /* halo */);
  auto const [width, ascent, descent] = GetBounds(line);
  double const margin = 2 * GetHaloReach(style);
  auto const widthPx = static_cast<size_t>(std::ceil(std::max(width + margin, capsuleSize.x + 2.0)));
  auto const heightPx = static_cast<size_t>(std::ceil(std::max(ascent + descent + margin, capsuleSize.y + 2.0)));
  CGContextRef const context = CreateFlippedContext(widthPx, heightPx, false /* isOpaque */);
  if (fill >> 24)
  {
    CGRect const rect =
        CGRectMake((widthPx - capsuleSize.x) / 2.0, (heightPx - capsuleSize.y) / 2.0, capsuleSize.x, capsuleSize.y);
    CGPathRef const path = CGPathCreateWithRoundedRect(rect, capsuleSize.y / 2, capsuleSize.y / 2, nullptr);
    SetFillColor(context, fill);
    CGContextAddPath(context, path);
    CGContextFillPath(context);
    CGPathRelease(path);
    if (edge >> 24)
    {
      double const width = style.m_fontSize * cpu_render::kCapsuleEdgeShare;
      CGRect const inner = CGRectInset(rect, width / 2, width / 2);
      double const radius = inner.size.height / 2;
      CGPathRef const edgePath = CGPathCreateWithRoundedRect(inner, radius, radius, nullptr);
      SetStrokeColor(context, edge);
      CGContextSetLineWidth(context, width);
      CGContextAddPath(context, edgePath);
      CGContextStrokePath(context);
      CGPathRelease(edgePath);
    }
  }
  // The context is flipped, glyphs are not.
  CGContextSetTextMatrix(context, CGAffineTransformMakeScale(1, -1));
  CGPoint const origin = CGPointMake((widthPx - width) / 2, (heightPx + ascent - descent) / 2);
  if (style.m_haloColor >> 24)
  {
    CTLineRef const halo = CreateLine(text.m_text, style, true /* halo */);
    CGContextSetLineJoin(context, kCGLineJoinRound);
    DrawLineOfText(context, halo, origin);
    CFRelease(halo);
  }
  DrawLineOfText(context, line, origin);
  CFRelease(line);
  CGImageRef const image = CGBitmapContextCreateImage(context);
  CGContextRelease(context);
  m_images.emplace(std::move(key), image);
  return image;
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

CGImageRef LabelImages::GetMark(wearable::UserFrame::Mark const & mark)
{
  Key key{std::to_string(static_cast<int>(mark.m_shape)) + mark.m_letter,
          mark.m_radius,
          mark.m_color,
          mark.m_outlineColor,
          0,
          0,
          {}};
  if (auto const it = m_images.find(key); it != m_images.end())
    return it->second;

  // The rim, its shadow and a pixel for smooth edges.
  bool const isHalo = mark.m_shape == wearable::MarkShape::Halo;
  CGFloat const r = mark.m_radius, outline = mark.m_outlineWidth;
  auto const half = static_cast<size_t>(std::ceil(r + (isHalo ? 0 : 4 * outline) + 1));
  CGContextRef const context = CreateFlippedContext(2 * half, 2 * half, false /* isOpaque */);
  CGFloat const c = half;
  auto const circle = [c](CGFloat radius) { return CGRectMake(c - radius, c - radius, 2 * radius, 2 * radius); };
  if (isHalo)
  {
    SetFillColor(context, mark.m_color);
    CGContextFillEllipseInRect(context, circle(r));
    SetStrokeColor(context, mark.m_outlineColor);
    CGContextSetLineWidth(context, outline);
    CGContextStrokeEllipseInRect(context, circle(r - outline / 2));
  }
  else
  {
    // As Google's places: a disc in the color with a white rim over a soft shadow, a white sign inside.
    CGContextSaveGState(context);
    CGColorRef const shadow = CGColorCreateSRGB(0, 0, 0, 0.45);
    CGContextSetShadowWithColor(context, CGSizeMake(0, -0.8 * outline), 2 * outline, shadow);
    CGColorRelease(shadow);
    SetFillColor(context, mark.m_outlineColor);
    CGContextFillEllipseInRect(context, circle(r + outline));
    CGContextRestoreGState(context);
    SetFillColor(context, mark.m_color);
    CGContextFillEllipseInRect(context, circle(r));
    SetFillColor(context, mark.m_outlineColor);
    if (mark.m_shape == wearable::MarkShape::Heart)
    {
      AddHeart(context, m2::PointF(c, c - 0.03 * r), 0.56 * r);
      CGContextFillPath(context);
    }
    else if (mark.m_shape != wearable::MarkShape::Plain)
    {
      CGContextFillEllipseInRect(context, circle(0.32 * r));
    }
    if (!mark.m_letter.empty())
    {
      CTLineRef const line =
          CreateLine(mark.m_letter, {mark.m_letterSize, mark.m_outlineColor, 0 /* haloColor */}, false /* halo */);
      auto const [width, ascent, descent] = GetBounds(line);
      // The context is flipped, glyphs are not.
      CGContextSetTextMatrix(context, CGAffineTransformMakeScale(1, -1));
      DrawLineOfText(context, line, CGPointMake(c - width / 2, c + (ascent - descent) / 2));
      CFRelease(line);
    }
  }
  CGImageRef const image = CGBitmapContextCreateImage(context);
  CGContextRelease(context);
  m_images.emplace(std::move(key), image);
  return image;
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
}
}  // namespace watch
