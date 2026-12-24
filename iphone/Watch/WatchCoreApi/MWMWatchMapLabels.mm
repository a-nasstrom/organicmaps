#import "MWMWatchMapLabels+Core.h"

#include "wearable/map_labels.hpp"

@implementation MWMWatchMapLabel

- (instancetype)initWithImage:(CGImageRef)image center:(m2::PointF const &)center size:(CGSize)size angle:(double)angle
{
  self = [super init];
  if (self)
  {
    _image = CGImageRetain(image);
    _centerPx = CGPointMake(center.x, center.y);
    _sizePx = size;
    _angle = angle;
  }
  return self;
}

// Drawn in the size it was made in.
- (instancetype)initWithImage:(CGImageRef)image center:(m2::PointF const &)center angle:(double)angle
{
  return [self initWithImage:image
                      center:center
                        size:CGSizeMake(CGImageGetWidth(image), CGImageGetHeight(image))
                       angle:angle];
}

- (void)dealloc
{
  CGImageRelease(_image);
}

@end

@implementation MWMWatchMapBadge

- (instancetype)initWithBadge:(cpu_render::PlacedBadge const &)badge
{
  self = [super init];
  if (self)
  {
    _isDot = badge.m_isDot;
    if (!badge.m_isDot)
      _symbol = static_cast<MWMWatchAheadKind>(wearable::GetBadgeSymbol(badge.m_kind));
    _centerPx = CGPointMake(badge.m_center.x, badge.m_center.y);
    _radiusPx = badge.m_radius;
    _symbolSizePx = badge.m_symbolSize;
    _fillArgb = badge.m_fillColor;
    _symbolArgb = badge.m_symbolColor;
  }
  return self;
}

@end

@implementation MWMWatchMapLabels

- (instancetype)initWithPlaced:(cpu_render::PlacedOverlays const &)placed
                         marks:(std::vector<wearable::UserFrame::Mark> const &)marks
                       symbols:(watch::SymbolImages &)symbols
                        images:(watch::LabelImages &)images
{
  self = [super init];
  if (self)
  {
    NSMutableArray<MWMWatchMapLabel *> * labels = [NSMutableArray array];
    for (auto const & mark : marks)
      [labels addObject:[[MWMWatchMapLabel alloc] initWithImage:images.GetMark(mark) center:mark.m_center angle:0]];
    for (auto const & symbol : placed.m_symbols)
    {
      CGImageRef const image = symbols.Get(symbol.m_name);
      if (!image)
        continue;
      auto const & r = symbol.m_rect;
      [labels addObject:[[MWMWatchMapLabel alloc] initWithImage:image
                                                         center:r.Center()
                                                           size:CGSizeMake(r.SizeX(), r.SizeY())
                                                          angle:0]];
    }
    for (auto const & text : placed.m_texts)
      [labels addObject:[[MWMWatchMapLabel alloc] initWithImage:images.GetText(text)
                                                         center:text.m_center
                                                          angle:text.m_angle]];
    _labels = labels;

    NSMutableArray<MWMWatchMapBadge *> * badges = [NSMutableArray array];
    for (auto const & badge : placed.m_badges)
      [badges addObject:[[MWMWatchMapBadge alloc] initWithBadge:badge]];
    _badges = badges;

    auto const capsuleLabel = [&images](cpu_render::PlacedCapsule const & capsule)
    {
      return [[MWMWatchMapLabel alloc] initWithImage:images.GetCapsule(capsule) center:capsule.m_text.m_center angle:0];
    };
    NSMutableArray<MWMWatchMapLabel *> * capsules = [NSMutableArray array];
    for (auto const & capsule : placed.m_capsules)
      [capsules addObject:capsuleLabel(capsule)];
    _capsules = capsules;
    _wayName = placed.m_wayName ? capsuleLabel(*placed.m_wayName) : nil;
  }
  return self;
}

@end
