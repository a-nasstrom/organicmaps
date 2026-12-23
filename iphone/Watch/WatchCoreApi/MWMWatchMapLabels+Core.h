#import "MWMWatchMapLabels.h"

#import "WatchCanvas.hpp"

@interface MWMWatchMapLabels (Core)

/// The images are made once and kept in `images`.
- (instancetype)initWithPlaced:(cpu_render::PlacedOverlays const &)placed
                         marks:(std::vector<wearable::UserFrame::Mark> const &)marks
                       symbols:(watch::SymbolImages &)symbols
                        images:(watch::LabelImages &)images;

@end
