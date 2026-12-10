cmake_minimum_required(VERSION 3.20)
project(musicserver)

find_package(Git REQUIRED)

include(ExternalProject)
set(FETCHCONTENT_QUIET FALSE)

execute_process(
  COMMAND ${GIT_EXECUTABLE} rev-parse --short HEAD
  OUTPUT_VARIABLE GIT_SHORT_HASH
  OUTPUT_STRIP_TRAILING_WHITESPACE
)

set(MS_TAGLIB_VERSION "2.2.1")
set(MS_SNDFILE_VERSION "1.2.2")

option(MS_EMB_TAGLIB "Build taglib from source for embedding" OFF)
option(MS_EMB_EBUR128 "Build ebur128 from source for embedding" ON)
option(MS_EMB_EBUR128_JNI "Build ebur128 from source for embedding with JNI" OFF)
option(MS_USE_SNDFILE "Link sndfile as source" ON)
option(MS_EMB_SNDFILE "Build sndfile from source for embedding" OFF)

option(MS_BUILD_BIN "Build the music server executable" OFF)
option(MS_BUILD_LIB_SHARED "Build libmusicserver.so (shared library)" OFF)
option(MS_BUILD_LIB_STATIC "Build libmusicserver.a (static library, c-archive)" OFF)
option(MS_BUILD_ANDROID "Build for Android" OFF)
if(MS_BUILD_ANDROID)
  option(MS_USE_AVFORMAT "Use libavformat/libavcodec for audio decoding" OFF)
else()
  option(MS_USE_AVFORMAT "Use libavformat/libavcodec for audio decoding" ON)
endif()
option(MS_USE_CCACHE "Use ccache if available" ON)
option(MS_INSTALL_SHARED "Install shared libraries" OFF)

if(MS_USE_CCACHE)
  find_program(CCACHE_PROGRAM ccache)
  if(CCACHE_PROGRAM)
    set(CMAKE_C_COMPILER_LAUNCHER "${CCACHE_PROGRAM}")
    set(CMAKE_CXX_COMPILER_LAUNCHER "${CCACHE_PROGRAM}")
  endif()
endif()

# ----------------------------------------------------------------------
# Build flags for Go
# ----------------------------------------------------------------------
set(GOFLAGS "")
list(APPEND GOFLAGS "-v")
list(APPEND GOFLAGS "-ldflags=-X musicserver/internal/api.Version=${GIT_SHORT_HASH}")

### Dep: avformat (checked early so it takes priority over sndfile)
set(HAVE_AVFORMAT OFF)
if(MS_USE_AVFORMAT)
  find_package(PkgConfig QUIET)
  if(PKG_CONFIG_FOUND)
    pkg_check_modules(AVFORMAT QUIET libavformat libavcodec libavutil libswresample)
    if(AVFORMAT_FOUND)
      set(HAVE_AVFORMAT ON)
    endif()
  endif()
endif()

# Collect build tags in a list
set(GO_TAGS "")

if(MS_EMB_EBUR128)
  list(APPEND GO_TAGS "has_ebur128")
endif()
if(HAVE_AVFORMAT)
  list(APPEND GO_TAGS "has_avformat")
endif()
if((MS_USE_SNDFILE OR MS_EMB_SNDFILE) AND NOT HAVE_AVFORMAT)
  list(APPEND GO_TAGS "has_sndfile")
endif()
if(MS_BUILD_LIB_SHARED OR MS_BUILD_LIB_STATIC)
  list(APPEND GO_TAGS "msrv_lib")
endif()
if(GO_TAGS)
  string(JOIN " " GO_TAGS_STR ${GO_TAGS})
  list(APPEND GOFLAGS -tags=${GO_TAGS_STR})
endif()

set(MS_GOENV "")
list(APPEND MS_GOENV "CC=${CMAKE_C_COMPILER}" "CXX=${CMAKE_CXX_COMPILER}")
if(MS_BUILD_ANDROID)
  list(APPEND MS_GOENV "CGO_ENABLED=1" "GOOS=android")

  if(NOT DEFINED MS_GOARCH)
    message(FATAL_ERROR "MS_GOARCH must be set")
  endif()
  list(APPEND MS_GOENV "GOARCH=${MS_GOARCH}")
endif()

# Helper for PKG_CONFIG_PATH
set(MS_PKG_CONFIG_PATH "")

### Dep: taglib
if(MS_EMB_TAGLIB)
  set(MS_TAGLIB_PREFIX ${CMAKE_BINARY_DIR}/taglib_install)
  ExternalProject_Add(taglib_project
    URL https://github.com/taglib/taglib/releases/download/v${MS_TAGLIB_VERSION}/taglib-${MS_TAGLIB_VERSION}.tar.gz
    URL_HASH SHA256=7e76b5299dcef427c486bffe455098470c8da91cf3ccb9ea804893df57389b5e
    CMAKE_ARGS
      -DENABLE_CCACHE=${MS_USE_CCACHE}
      -DBUILD_SHARED_LIBS=OFF
      -DBUILD_TESTING=OFF
      -DCMAKE_BUILD_TYPE=MinSizeRel
      -DCMAKE_INSTALL_PREFIX=${MS_TAGLIB_PREFIX}
      -DWITH_ZLIB=OFF
      -DCMAKE_C_COMPILER=${CMAKE_C_COMPILER}
      -DCMAKE_CXX_COMPILER=${CMAKE_CXX_COMPILER}
      -DCMAKE_C_COMPILER_LAUNCHER=${CMAKE_C_COMPILER_LAUNCHER}
      -DCMAKE_CXX_COMPILER_LAUNCHER=${CMAKE_CXX_COMPILER_LAUNCHER}
  )
  list(APPEND MS_PKG_CONFIG_PATH "${MS_TAGLIB_PREFIX}/lib/pkgconfig")
  set(TAGLIB_DEP taglib_project)
else()
  find_package(PkgConfig REQUIRED)
  pkg_check_modules(TAGLIB REQUIRED taglib)
  set(TAGLIB_DEP "")
endif()

### Dep: ebur128
if(MS_EMB_EBUR128)
  set(BUILD_SHARED_LIBS OFF)
  set(BUILD_STATIC_LIBS ON)
  set(INSTALL_PKGCONFIG OFF)
  add_subdirectory(vendored/libebur128)
  unset(BUILD_SHARED_LIBS)
  unset(BUILD_STATIC_LIBS)
  unset(INSTALL_PKGCONFIG)
  list(APPEND MS_PKG_CONFIG_PATH "${CMAKE_BINARY_DIR}/vendored/libebur128/ebur128")
  set(EBUR128_DEP ebur128)
endif()

### Dep: sndfile
set(SNDFILE_DEP "")
if(MS_EMB_SNDFILE AND NOT HAVE_AVFORMAT)
  set(MS_SNDFILE_PREFIX ${CMAKE_BINARY_DIR}/sndfile_install)
  ExternalProject_Add(sndfile_project
    URL  https://github.com/libsndfile/libsndfile/releases/download/${MS_SNDFILE_VERSION}/libsndfile-${MS_SNDFILE_VERSION}.tar.xz
    URL_HASH SHA256=3799ca9924d3125038880367bf1468e53a1b7e3686a934f098b7e1d286cdb80e
    CMAKE_ARGS
      -DENABLE_CCACHE=${MS_USE_CCACHE}
      -DENABLE_STATIC_RUNTIME=ON
      -DBUILD_SHARED_LIBS=OFF
      -DBUILD_TESTING=OFF
      -DCMAKE_BUILD_TYPE=MinSizeRel
      -DCMAKE_POLICY_VERSION_MINIMUM=3.5
      -DCMAKE_INSTALL_PREFIX=${MS_SNDFILE_PREFIX}
      -DCMAKE_C_COMPILER=${CMAKE_C_COMPILER}
      -DCMAKE_CXX_COMPILER=${CMAKE_CXX_COMPILER}
      -DCMAKE_C_COMPILER_LAUNCHER=${CMAKE_C_COMPILER_LAUNCHER}
      -DCMAKE_CXX_COMPILER_LAUNCHER=${CMAKE_CXX_COMPILER_LAUNCHER}
  )
  list(APPEND MS_PKG_CONFIG_PATH "${MS_SNDFILE_PREFIX}/lib/pkgconfig")
  set(SNDFILE_DEP sndfile_project)
elseif(MS_USE_SNDFILE AND NOT HAVE_AVFORMAT)
  find_package(PkgConfig REQUIRED)
  pkg_check_modules(SNDFILE REQUIRED sndfile)
  list(APPEND MS_PKG_CONFIG_PATH "${SNDFILE_PREFIX}/lib/pkgconfig")
  set(SNDFILE_DEP "")
endif()

### Consolidate PKG_CONFIG_PATH
if(MS_PKG_CONFIG_PATH)
  string(JOIN ":" MS_PKG_CONFIG_PATH_STR ${MS_PKG_CONFIG_PATH})
  list(APPEND MS_GOENV "PKG_CONFIG_PATH=${MS_PKG_CONFIG_PATH_STR}")
endif()

### Frontend (embedded into the binary only)
if(MS_BUILD_BIN)
  add_subdirectory(frontend)
endif()

set(BACKEND_DEPS ${TAGLIB_DEP} ${SNDFILE_DEP} ${EBUR128_DEP})
if(MS_BUILD_BIN)
  list(PREPEND BACKEND_DEPS frontend)
endif()

### Music Server executable
if(MS_BUILD_BIN)
  add_custom_target(musicserver ALL
    COMMAND ${CMAKE_COMMAND} -E env ${MS_GOENV} go build -o ${CMAKE_BINARY_DIR}/musicserver ${GOFLAGS} .
    WORKING_DIRECTORY ${CMAKE_SOURCE_DIR}
    DEPENDS ${BACKEND_DEPS} FORCE
    COMMENT "Building musicserver"
    VERBATIM
  )

  install(PROGRAMS ${CMAKE_BINARY_DIR}/musicserver DESTINATION bin)
endif()

### Music Server library
if(MS_BUILD_ANDROID)
  set(MS_LIB_MODE c-shared)
  set(MS_LIB_FILENAME libmusicserver.so)
elseif(MS_BUILD_LIB_STATIC)
  set(MS_LIB_MODE c-archive)
  set(MS_LIB_FILENAME libmusicserver.a)
else()
  set(MS_LIB_MODE c-shared)
  set(MS_LIB_FILENAME libmusicserver.so)
endif()

if(MS_BUILD_LIB_SHARED OR MS_BUILD_LIB_STATIC)
  list(APPEND MS_GOENV "CGO_ENABLED=1")
  add_custom_command(
    OUTPUT ${CMAKE_BINARY_DIR}/${MS_LIB_FILENAME} ${CMAKE_BINARY_DIR}/libmusicserver.h FORCE
    COMMAND ${CMAKE_COMMAND} -E env ${MS_GOENV} go build -buildmode=${MS_LIB_MODE} -o ${CMAKE_BINARY_DIR}/${MS_LIB_FILENAME} ${GOFLAGS} musicserver
    WORKING_DIRECTORY ${CMAKE_SOURCE_DIR}
    DEPENDS ${BACKEND_DEPS} FORCE
    COMMENT "Building ${MS_LIB_FILENAME} and libmusicserver.h"
    VERBATIM
  )

  add_custom_target(libmusicserver ALL
    DEPENDS ${CMAKE_BINARY_DIR}/${MS_LIB_FILENAME} ${CMAKE_BINARY_DIR}/libmusicserver.h
  )

  if(MS_BUILD_ANDROID)
    set(MSRV_BIND_SOURCES jni/libmusicserver.c)
    if(MS_EMB_EBUR128_JNI)
      list(APPEND MSRV_BIND_SOURCES jni/libebur128.c)
      list(APPEND MSRV_BIND_SOURCES vendored/libebur128/ebur128/ebur128.c)
    endif()
    add_library(musicserverbind SHARED ${MSRV_BIND_SOURCES})
    if(MS_EMB_EBUR128_JNI)
      target_include_directories(musicserverbind PRIVATE "vendored/libebur128/ebur128")
    endif()

    set_target_properties(musicserverbind PROPERTIES PREFIX "lib" IMPORT_PREFIX "lib")
    target_include_directories(musicserverbind PRIVATE ${CMAKE_BINARY_DIR}) # libmusicserver.h
    target_link_directories(musicserverbind PRIVATE ${CMAKE_BINARY_DIR}) # libmusicserver.so
    target_link_libraries(musicserverbind PRIVATE musicserver)
    add_dependencies(musicserverbind libmusicserver)

    install(FILES ${CMAKE_BINARY_DIR}/libmusicserver.so DESTINATION lib/${MS_APKARCH})
    install(TARGETS musicserverbind DESTINATION lib/${MS_APKARCH})
    if(MS_INSTALL_SHARED)
      # configure_file(cmake/install_taglib.cmake.in cmake/install_taglib.cmake @ONLY)
      # install the true, non-symlinked version
      # install(SCRIPT ${CMAKE_BINARY_DIR}/cmake/install_taglib.cmake)
    endif()
  else()
    install(FILES ${CMAKE_BINARY_DIR}/${MS_LIB_FILENAME} DESTINATION lib)
    install(FILES ${CMAKE_BINARY_DIR}/libmusicserver.h DESTINATION include)
  endif()
endif()

add_custom_target(FORCE)

### Related libraries for android
if(MS_INSTALL_SHARED)
  if(MS_SYSROOT STREQUAL "")
    message(FATAL_ERROR "MS_SYSROOT must be set")
  endif()
  if(MS_SYSROOT_TRIPLET STREQUAL "")
    message(FATAL_ERROR "MS_SYSROOT_TRIPLET must be set")
  endif()
  install(FILES "${MS_SYSROOT}/usr/lib/${MS_SYSROOT_TRIPLET}/libc++_shared.so" DESTINATION lib/${MS_APKARCH})
endif()
