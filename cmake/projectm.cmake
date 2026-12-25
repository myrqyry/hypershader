# Linux native projectM renderer. The library is a pinned source dependency,
# statically linked into the GPL module; no runtime service or system libprojectM
# package is required. Other platforms retain the existing shader source until
# independently qualified native GL context ownership is implemented.
if(NOT OS_LINUX)
  return()
endif()
include(ExternalProject)
find_package(OpenGL REQUIRED COMPONENTS OpenGL EGL GLX)
find_package(X11 REQUIRED)
find_package(Python3 COMPONENTS Interpreter REQUIRED)

set(HS_PROJECTM_ARCHIVE
    "https://github.com/projectM-visualizer/projectm/releases/download/v4.1.8/libprojectM-4.1.8.tar.gz"
    CACHE STRING "Verified projectM 4.1.8 release archive URL or local cached archive")
set(_pm_prefix "${CMAKE_CURRENT_BINARY_DIR}/projectm-prefix")
set(_pm_archive "${_pm_prefix}/lib/libprojectM-4.a")
file(MAKE_DIRECTORY "${_pm_prefix}/include")
ExternalProject_Add(hs_projectm_build
  URL "${HS_PROJECTM_ARCHIVE}"
  URL_HASH SHA256=f72135e8b8e5fd807f908537255b41ac7ba4830309265e830cb756535487239e
  DOWNLOAD_EXTRACT_TIMESTAMP TRUE
  PATCH_COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/cmake/projectm-texture-boundary.py" <SOURCE_DIR>
  INSTALL_DIR "${_pm_prefix}"
  CMAKE_ARGS
    "-DCMAKE_INSTALL_PREFIX=<INSTALL_DIR>"
    -DCMAKE_INSTALL_LIBDIR=lib
    -DCMAKE_BUILD_TYPE=Release
    -DCMAKE_POSITION_INDEPENDENT_CODE=ON
    -DBUILD_SHARED_LIBS=OFF
    -DENABLE_SYSTEM_PROJECTM_EVAL=OFF
    -DENABLE_INSTALL=ON
    -DENABLE_PLAYLIST=OFF
    -DBUILD_TESTING=OFF
  BUILD_COMMAND "${CMAKE_COMMAND}" --build <BINARY_DIR> --config Release --parallel 2
  BUILD_BYPRODUCTS "${_pm_archive}"
)
add_library(hs_projectm STATIC IMPORTED GLOBAL)
set_target_properties(hs_projectm PROPERTIES
  IMPORTED_LOCATION "${_pm_archive}"
  INTERFACE_INCLUDE_DIRECTORIES "${_pm_prefix}/include"
)
add_dependencies(hs_projectm hs_projectm_build)
add_dependencies(${CMAKE_PROJECT_NAME} hs_projectm_build)
target_compile_definitions(${CMAKE_PROJECT_NAME} PRIVATE HS_HAVE_PROJECTM=1 PROJECTM_STATIC_DEFINE=1)
target_link_libraries(${CMAKE_PROJECT_NAME} PRIVATE hs_projectm OpenGL::OpenGL OpenGL::EGL OpenGL::GLX X11::X11 ${CMAKE_DL_LIBS})
