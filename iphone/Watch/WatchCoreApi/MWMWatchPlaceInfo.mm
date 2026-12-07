#import "MWMWatchPlaceInfo+Core.h"

@implementation MWMWatchScheduleRow

- (instancetype)initWithRow:(wearable::ScheduleRow const &)row
{
  self = [super init];
  if (self)
  {
    _firstWeekday = static_cast<NSInteger>(row.m_firstDay);
    _lastWeekday = static_cast<NSInteger>(row.m_lastDay);
    _allDay = row.m_allDay;
    NSMutableArray<NSNumber *> * minutes = [NSMutableArray arrayWithCapacity:row.m_shifts.size() * 2];
    for (auto const & [start, end] : row.m_shifts)
    {
      [minutes addObject:@(start)];
      [minutes addObject:@(end)];
    }
    _shiftMinutes = [minutes copy];
  }
  return self;
}

@end

@implementation MWMWatchPlaceInfo

- (instancetype)initWithInfo:(wearable::PlaceInfo const &)info
{
  self = [super init];
  if (self)
  {
    _title = @(info.m_title.c_str());
    _secondaryTitle = @(info.m_secondaryTitle.c_str());
    _types = @(info.m_types.c_str());
    _cuisines = @(info.m_cuisines.c_str());
    _openingHours = @(info.m_openingHours.c_str());
    NSMutableArray<NSString *> * phones = [NSMutableArray arrayWithCapacity:info.m_phones.size()];
    for (auto const & phone : info.m_phones)
      [phones addObject:@(phone.c_str())];
    _phones = [phones copy];
    _operatorName = @(info.m_operator.c_str());
    _level = @(info.m_level.c_str());
    _wheelchair = @(info.m_wheelchair.c_str());
    if (info.m_internet != feature::Internet::Unknown)
      _hasInternet = @(info.m_internet != feature::Internet::No);
    _hasAtm = info.m_hasAtm;
    double elevation;
    if (strings::to_double(info.m_elevation, elevation))
      _elevation = @(elevation);
    _placeDescription = @(info.m_description.c_str());
    _wikiDescription = @(info.m_wikiDescription.c_str());
  }
  return self;
}

+ (MWMWatchOpeningState)openingStateOf:(NSString *)openingHours
                                    at:(NSDate *)date
                            nextChange:(NSDate * _Nullable * _Nullable)nextChange
{
  auto const status = wearable::GetOpeningHoursStatus(openingHours.UTF8String, date.timeIntervalSince1970);
  if (nextChange)
    *nextChange = status.m_nextChange > 0 ? [NSDate dateWithTimeIntervalSince1970:status.m_nextChange] : nil;
  switch (status.m_state)
  {
  case wearable::OpeningHoursStatus::State::Unknown: return MWMWatchOpeningStateUnknown;
  case wearable::OpeningHoursStatus::State::Open: return MWMWatchOpeningStateOpen;
  case wearable::OpeningHoursStatus::State::Closed: return MWMWatchOpeningStateClosed;
  case wearable::OpeningHoursStatus::State::AllDay: return MWMWatchOpeningStateAllDay;
  }
}

+ (NSArray<NSString *> *)coordinateFormatsOf:(CLLocationCoordinate2D)coordinate
{
  NSMutableArray<NSString *> * formats = [NSMutableArray array];
  for (auto const & format : wearable::FormatCoordinates({coordinate.latitude, coordinate.longitude}))
    [formats addObject:@(format.c_str())];
  return [formats copy];
}

+ (nullable NSArray<MWMWatchScheduleRow *> *)weekScheduleOf:(NSString *)openingHours today:(NSInteger)today
{
  auto const rows = wearable::GetWeekSchedule(openingHours.UTF8String, static_cast<osmoh::Weekday>(today));
  if (!rows)
    return nil;
  NSMutableArray<MWMWatchScheduleRow *> * result = [NSMutableArray arrayWithCapacity:rows->size()];
  for (auto const & row : *rows)
    [result addObject:[[MWMWatchScheduleRow alloc] initWithRow:row]];
  return [result copy];
}

@end
