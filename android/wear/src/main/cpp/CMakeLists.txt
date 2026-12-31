project(organicmaps_wear C CXX)

# The watch's JNI bridge to libs/wearable: no drape, no map::Framework (docs/WEARABLES_WEAROS.md).
set(SRC
  app/organicmaps/wear/core/Bytes.hpp
  app/organicmaps/wear/core/WearCatalog.cpp
  app/organicmaps/wear/core/WearCatalog.hpp
  app/organicmaps/wear/core/WearCatalogJni.cpp
  app/organicmaps/wear/core/WearCompassJni.cpp
  app/organicmaps/wear/core/WearDraftJni.cpp
  app/organicmaps/wear/core/WearGlideJni.cpp
  app/organicmaps/wear/core/WearLibraryJni.cpp
  app/organicmaps/wear/core/WearMap.cpp
  app/organicmaps/wear/core/WearMap.hpp
  app/organicmaps/wear/core/WearMapJni.cpp
  app/organicmaps/wear/core/WearMetricsJni.cpp
  app/organicmaps/wear/core/WearNoticeJni.cpp
  app/organicmaps/wear/core/WearPlatform.cpp
  app/organicmaps/wear/core/WearPlatform.hpp
  app/organicmaps/wear/core/WearRestJni.cpp
  app/organicmaps/wear/core/WearRouter.cpp
  app/organicmaps/wear/core/WearRouter.hpp
  app/organicmaps/wear/core/WearRouterJni.cpp
  app/organicmaps/wear/core/WearSearchJni.cpp
  app/organicmaps/wear/core/WearSessionJni.cpp
  app/organicmaps/wear/core/WearSidePanelJni.cpp
)

omim_add_library(${PROJECT_NAME} SHARED ${SRC})
target_include_directories(${PROJECT_NAME} PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(${PROJECT_NAME}
  PRIVATE
    wearable
    kml
    ge0
    log
)
