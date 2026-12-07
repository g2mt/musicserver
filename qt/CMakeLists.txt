cmake_minimum_required(VERSION 3.20)
project(musicserver_qt)

set(CMAKE_AUTOMOC ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

set(MS_DIR ${CMAKE_CURRENT_SOURCE_DIR}/..)

set(MS_GOARCH "amd64" CACHE STRING "Go target architecture (amd64, arm64)")
set(QT_APP_BINARY "musicserver-qt" CACHE STRING "Qt application binary output name")
set(MS_QT_DESKTOP_FILE "musicserver-qt.desktop" CACHE STRING
    "Qt application desktop entry file name")
set(QT_MIN_VERSION "6.2" CACHE STRING "Minimum Qt version")
option(MS_ENABLE_MPRIS "Enable MPRIS integration" ON)
option(MS_ENABLE_MPV
  "Use libmpv for audio playback (enables amplification and normalization)" ON)
option(MS_USE_AVFORMAT "Use libavformat/libavcodec for audio decoding" ON)

find_package(Qt6 ${QT_MIN_VERSION} REQUIRED COMPONENTS Core Widgets Multimedia Concurrent)
if(MS_ENABLE_MPRIS)
  find_package(Qt6 ${QT_MIN_VERSION} REQUIRED COMPONENTS DBus)
endif()

find_package(PkgConfig REQUIRED)
pkg_check_modules(TAGLIB REQUIRED taglib)
if(MS_ENABLE_MPV)
  pkg_check_modules(MPV REQUIRED IMPORTED_TARGET mpv)
endif()

set(HAVE_AVFORMAT OFF)
if(MS_USE_AVFORMAT)
  pkg_check_modules(AVFORMAT QUIET IMPORTED_TARGET libavformat libavcodec libavutil libswresample)
  if(AVFORMAT_FOUND)
    set(HAVE_AVFORMAT ON)
  endif()
endif()

### Backend — libmusicserver.a built for the native target
set(BACKEND_BUILD_DIR ${CMAKE_CURRENT_BINARY_DIR}/backend)
set(BACKEND_INSTALL_DIR ${CMAKE_CURRENT_BINARY_DIR})
if(HAVE_AVFORMAT)
  set(MS_BACKEND_AVFORMAT ON)
  set(MS_BACKEND_SNDFILE OFF)
else()
  set(MS_BACKEND_AVFORMAT OFF)
  set(MS_BACKEND_SNDFILE ON)
endif()

add_custom_target(backend ALL
  COMMAND ${CMAKE_COMMAND}
    -S ${MS_DIR}
    -B ${BACKEND_BUILD_DIR}
    -DMS_BUILD_BIN=OFF
    -DMS_BUILD_LIB_STATIC=ON
    -DMS_GOARCH=${MS_GOARCH}
    -DMS_EMB_EBUR128=ON
    -DMS_USE_AVFORMAT=${MS_BACKEND_AVFORMAT}
    -DMS_USE_SNDFILE=${MS_BACKEND_SNDFILE}
  COMMAND ${CMAKE_COMMAND}
    --build ${BACKEND_BUILD_DIR}
    --target libmusicserver
  COMMAND ${CMAKE_COMMAND}
    --install ${BACKEND_BUILD_DIR}
    --prefix ${BACKEND_INSTALL_DIR}
  COMMENT "Building libmusicserver.a for ${MS_GOARCH}"
  VERBATIM
)

### Native Qt application
set(QT_SOURCES
  src/main.cpp
  src/ApiClient.cpp
  src/AppState.cpp
  src/AppMainWindow.cpp
  src/BookmarksWidget.cpp
  src/CurrentTrackWidget.cpp
  src/FileBrowserWidget.cpp
  src/ProgressWidget.cpp
  src/SettingsWidget.cpp
  src/MusicPlayer.cpp
  src/NativeAudioPlayer.cpp
  src/TrackDelegate.cpp
  src/TrackListModel.cpp
  src/TrackListView.cpp
  src/TrackNavigationMenu.cpp
)

set(QT_HEADERS
  src/ApiClient.h
  src/AppState.h
  src/AppMainWindow.h
  src/BookmarksWidget.h
  src/CurrentTrackWidget.h
  src/FileBrowserWidget.h
  src/ProgressWidget.h
  src/SettingsWidget.h
  src/MusicPlayer.h
  src/NativeAudioPlayer.h
  src/TrackDelegate.h
  src/TrackListModel.h
  src/TrackListView.h
  src/TrackData.h
  src/TrackNavigationMenu.h
  src/TrackQueueState.h
  src/Bookmark.h
)

if(MS_ENABLE_MPRIS)
  list(APPEND QT_SOURCES src/Mpris.cpp)
  list(APPEND QT_HEADERS src/Mpris.h)
endif()

add_executable(musicserver_qt ${QT_SOURCES} ${QT_HEADERS})
target_compile_definitions(musicserver_qt PRIVATE
  "MS_QT_DESKTOP_FILE=\"${MS_QT_DESKTOP_FILE}\"")

if(MS_ENABLE_MPRIS)
  target_compile_definitions(musicserver_qt PRIVATE MS_ENABLE_MPRIS)
endif()
if(MS_ENABLE_MPV)
  target_compile_definitions(musicserver_qt PRIVATE MS_ENABLE_MPV)
endif()

set_target_properties(musicserver_qt PROPERTIES
  OUTPUT_NAME ${QT_APP_BINARY}
  RUNTIME_OUTPUT_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}
)

target_include_directories(musicserver_qt PRIVATE
  ${BACKEND_INSTALL_DIR}/include
  ${MS_DIR}/internal/lib/taglib
  ${TAGLIB_INCLUDE_DIRS}
)
target_link_libraries(musicserver_qt PRIVATE
  ${BACKEND_INSTALL_DIR}/lib/libmusicserver.a
  Qt6::Widgets
  Qt6::Multimedia
  Qt6::Concurrent
  ${TAGLIB_LIBRARIES}
  ebur128
)
if(HAVE_AVFORMAT)
  target_link_libraries(musicserver_qt PRIVATE PkgConfig::AVFORMAT)
else()
  target_link_libraries(musicserver_qt PRIVATE sndfile)
endif()
if(MS_ENABLE_MPRIS)
  target_link_libraries(musicserver_qt PRIVATE Qt6::DBus)
endif()
if(MS_ENABLE_MPV)
  target_link_libraries(musicserver_qt PRIVATE PkgConfig::MPV)
endif()
add_dependencies(musicserver_qt backend)

### Install — desktop entry and icon
include(GNUInstallDirs)

set(MS_QT_EXEC ${CMAKE_INSTALL_FULL_BINDIR}/${QT_APP_BINARY})
configure_file(
  ${CMAKE_CURRENT_SOURCE_DIR}/musicserver-qt.desktop.in
  ${CMAKE_CURRENT_BINARY_DIR}/${MS_QT_DESKTOP_FILE}
  @ONLY
)

install(PROGRAMS $<TARGET_FILE:musicserver_qt>
  DESTINATION ${CMAKE_INSTALL_BINDIR})
foreach(MS_ICON_SIZE 48 72 96 144 192)
  install(FILES ${MS_DIR}/branding/circle/${MS_ICON_SIZE}x${MS_ICON_SIZE}.png
    DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/${MS_ICON_SIZE}x${MS_ICON_SIZE}/apps
    RENAME musicserver-qt.png)
endforeach()
install(FILES ${CMAKE_CURRENT_BINARY_DIR}/${MS_QT_DESKTOP_FILE}
  DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)
