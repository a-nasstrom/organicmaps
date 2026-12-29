#import "MWMWatchMapIcon.h"

#include "wearable/list_icons.hpp"

namespace
{
// Decoded once: a glyph cut out of the picture is drawn often and would have it decoded each time.
CGImageRef CreateGlyphs() CF_RETURNS_RETAINED
{
  std::string const png = wearable::ReadListGlyphsPng();
  NSData * data = [NSData dataWithBytes:png.data() length:png.size()];
  CGDataProviderRef const provider = CGDataProviderCreateWithCFData((__bridge CFDataRef)data);
  CGImageRef const image = CGImageCreateWithPNGDataProvider(provider, nullptr, true, kCGRenderingIntentDefault);
  CGDataProviderRelease(provider);

  size_t const width = CGImageGetWidth(image), height = CGImageGetHeight(image);
  CGColorSpaceRef const space = CGColorSpaceCreateDeviceRGB();
  CGContextRef const context =
      CGBitmapContextCreate(nullptr, width, height, 8, 0, space, static_cast<uint32_t>(kCGImageAlphaPremultipliedLast));
  CGContextDrawImage(context, CGRectMake(0, 0, width, height), image);
  CGImageRef const decoded = CGBitmapContextCreateImage(context);
  CGContextRelease(context);
  CGColorSpaceRelease(space);
  CGImageRelease(image);
  return decoded;
}
}  // namespace

@implementation MWMWatchMapIcon
{
  wearable::IconGroup _group;
}

+ (double)glyphSize
{
  return wearable::kIconGlyphSize;
}

+ (nullable MWMWatchMapIcon *)iconOfAhead:(MWMWatchAheadKind)kind
{
  auto const icon = wearable::GetListIcon(static_cast<wearable::AheadKind>(kind));
  return icon ? [[MWMWatchMapIcon alloc] initWithIcon:*icon] : nil;
}

+ (nullable MWMWatchMapIcon *)iconOfCategory:(NSString *)key
{
  auto const icon = wearable::GetListIcon(std::string(key.UTF8String));
  return icon ? [[MWMWatchMapIcon alloc] initWithIcon:*icon] : nil;
}

- (instancetype)initWithIcon:(wearable::ListIcon const &)icon
{
  self = [super init];
  if (self)
  {
    static CGImageRef const glyphs = CreateGlyphs();
    auto const rect = wearable::GetListGlyphRect(icon);
    _group = icon.m_group;
    _glyph = CGImageCreateWithImageInRect(glyphs, CGRectMake(rect.minX(), rect.minY(), rect.SizeX(), rect.SizeY()));
  }
  return self;
}

- (void)dealloc
{
  CGImageRelease(_glyph);
}

- (MWMWatchMapIconColors)colorsInView:(MWMWatchView)view
{
  auto const coreView = static_cast<wearable::View>(view);
  auto const colors = wearable::GetIconColors(coreView, _group);
  return {colors.m_surface, colors.m_rim, colors.m_glyph, wearable::GetIconRimWidth(coreView)};
}

@end
