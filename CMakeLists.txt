cmake_minimum_required(VERSION 3.28)

include("${CMAKE_CURRENT_SOURCE_DIR}/cmake/common/bootstrap.cmake" NO_POLICY_SCOPE)

project(${_name} VERSION ${_version})

option(ENABLE_FRONTEND_API "Use obs-frontend-api for UI functionality" OFF)
option(ENABLE_QT "Use Qt functionality" OFF)
option(HYPERSHADER_NATIVE_GRAPH "Build optional native QtNodes graph authoring (pinned dependency)" OFF)
option(HYPERSHADER_EXTERNAL_SDK "Use an explicitly provisioned OBS SDK" OFF)
if(HYPERSHADER_EXTERNAL_SDK AND NOT EXISTS "${libobs_DIR}/libobsConfig.cmake")
  message(FATAL_ERROR "External SDK requires an explicit libobs_DIR")
endif()

option(USE_ONNX_RUNTIME "Enable ONNX Runtime for LLM and MediaPipe" OFF)
option(USE_LITERT "Enable native LiteRT (TFLite) support" OFF)
option(AUTO_ENABLE_ONNX_RUNTIME "Auto-enable ONNX Runtime support when available" ON)

option(HYPERSHADER_FORCE_OBS_MODULE_VER "Force OBS module version for local ABI mismatch" OFF)
option(HYPERSHADER_DEBUG_ACTIVE_MARKER "Emit DEBUG_ACTIVE marker at module load" OFF)
option(HYPERSHADER_USE_RUST "Link Rust hypershader_core staticlib for pure parsers" OFF)

include(compilerconfig)
include(defaults)
include(helpers)

add_library(${CMAKE_PROJECT_NAME} MODULE)

if(HYPERSHADER_FORCE_OBS_MODULE_VER)
  target_compile_definitions(${CMAKE_PROJECT_NAME} PRIVATE HYPERSHADER_FORCE_OBS_MODULE_VER)
endif()

if(HYPERSHADER_DEBUG_ACTIVE_MARKER)
  target_compile_definitions(${CMAKE_PROJECT_NAME} PRIVATE HYPERSHADER_DEBUG_ACTIVE_MARKER)
endif()

set_target_properties(
  ${CMAKE_PROJECT_NAME}
  PROPERTIES
    C_STANDARD 17
    C_STANDARD_REQUIRED ON
)

find_package(libobs REQUIRED)
target_link_libraries(${CMAKE_PROJECT_NAME} PRIVATE OBS::libobs)

# plugin-support is provided by obs-plugintemplate helpers (when src/plugin-support.c.in exists).
# Ensure it sees OBS headers + bmalloc/bfree declarations.
if(TARGET plugin-support)
  target_link_libraries(plugin-support PRIVATE OBS::libobs)
endif()

target_include_directories(
  ${CMAKE_PROJECT_NAME}
  PRIVATE
    src
    vendor/entt/single_include
    vendor/kissfft
)

set(
  PLUGIN_SOURCES
  src/filter-hypershader.c
  src/shader/anime4k_upscale.cpp
  src/shader/ravu_local.cpp
  src/shader/hs_pressure_bus.c
  src/interop/data_driver.cpp
  src/interop/restoration-pressure.cpp
  src/interop/artwork_driver.cpp
  src/interop/transport_driver.cpp
  src/interop/audience_driver.cpp
  src/channel_image_compat.c
  src/channel_image_worker.cpp
  src/shader/shader_metadata.c
  src/jsmn.c
  src/hyper_ui.c
  src/visualizer/milkdrop.cpp
  src/visualizer/milkdrop_catalog.cpp
  src/audio/audio_processor.c
    src/audio/music_timing.c
  src/hyper_audio.c
  src/imgproc/canny_edge.c
  src/llm/llm_engine.cpp
  src/llm/tokenizer.c
  src/mediapipe/mp_wrapper.cpp
  src/mediapipe/face_surface.c
  src/scene/scene_bridge.cpp
  vendor/kissfft/kiss_fftr.c
)

target_sources(${CMAKE_PROJECT_NAME} PRIVATE src/plugin-main.c ${PLUGIN_SOURCES})
include(cmake/projectm.cmake)

if(HYPERSHADER_USE_RUST)
  find_program(CARGO_EXECUTABLE cargo REQUIRED)
  set(HS_RUST_CRATE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/crates/hypershader-core")
  set(HS_RUST_LIB "${HS_RUST_CRATE_DIR}/target/release/${CMAKE_STATIC_LIBRARY_PREFIX}hypershader_core${CMAKE_STATIC_LIBRARY_SUFFIX}")
  add_custom_command(
    OUTPUT "${HS_RUST_LIB}"
    COMMAND "${CARGO_EXECUTABLE}" build --release --manifest-path "${HS_RUST_CRATE_DIR}/Cargo.toml"
    WORKING_DIRECTORY "${HS_RUST_CRATE_DIR}"
    DEPENDS "${HS_RUST_CRATE_DIR}/Cargo.toml" "${HS_RUST_CRATE_DIR}/src/lib.rs"
    COMMENT "Building Rust hypershader_core staticlib"
  )
  add_custom_target(hypershader_core_rs_build DEPENDS "${HS_RUST_LIB}")
  add_library(hypershader_core_rs STATIC IMPORTED GLOBAL)
  set_target_properties(hypershader_core_rs PROPERTIES IMPORTED_LOCATION "${HS_RUST_LIB}")
  add_dependencies(hypershader_core_rs hypershader_core_rs_build)
  target_link_libraries(${CMAKE_PROJECT_NAME} PRIVATE hypershader_core_rs)
  if(UNIX AND NOT APPLE)
    target_link_libraries(${CMAKE_PROJECT_NAME} PRIVATE pthread dl m)
  endif()
else()
  target_sources(${CMAKE_PROJECT_NAME} PRIVATE src/shader/shader_visibility.c)
endif()

# Isolate the exact HyperDSP C++20 formula compiler from the plugin's C++17 ABI.
add_library(hs_formula_core STATIC src/interop/formula_cache.cpp
    vendor/formula-core/formula-curve.cpp vendor/formula-core/tinyexpr/tinyexpr.c)
set_target_properties(hs_formula_core PROPERTIES C_STANDARD 17 C_STANDARD_REQUIRED ON
    CXX_STANDARD 20 CXX_STANDARD_REQUIRED ON
    POSITION_INDEPENDENT_CODE ON C_VISIBILITY_PRESET hidden CXX_VISIBILITY_PRESET hidden)
target_include_directories(hs_formula_core PRIVATE vendor/formula-core vendor/formula-core/tinyexpr)
find_package(Threads REQUIRED)
target_link_libraries(hs_formula_core PRIVATE Threads::Threads)
target_link_libraries(${CMAKE_PROJECT_NAME} PRIVATE hs_formula_core)

if(NOT ENABLE_FRONTEND_API AND NOT ENABLE_QT)
  target_compile_definitions(${CMAKE_PROJECT_NAME} PRIVATE HYPERSHADER_HEADLESS_ABI=1)
endif()

# Opt-in: use a separately provisioned, pinned FastNoise2 package. No downloads
# in a normal OBS plugin build and no dependency on the default runtime.
option(HYPERSHADER_FASTNOISE2 "Enable asynchronous FastNoise2 texture inputs" OFF)
if(HYPERSHADER_FASTNOISE2)
  find_package(FastNoise2 1.1.1 EXACT CONFIG REQUIRED)
  target_link_libraries(${CMAKE_PROJECT_NAME} PRIVATE FastNoise2::FastNoise)
  target_compile_definitions(${CMAKE_PROJECT_NAME} PRIVATE HS_HAVE_FASTNOISE2=1)
endif()


if(MSVC)
  # Visual Studio reliably serializes experimental C11 atomics as per-source
  # AdditionalOptions. Directory/cache C flags were accepted by CMake but
  # dropped from the generated .vcxproj on hosted MSVC 19.44.
  set(
    HYPERSHADER_MSVC_C_SOURCES
    src/plugin-main.c
    src/filter-hypershader.c
    src/channel_image_compat.c
    src/shader/shader_visibility.c
    src/shader/shader_metadata.c
    src/shader/hs_pressure_bus.c
    src/jsmn.c
    src/hyper_ui.c
    src/audio/audio_processor.c
    src/audio/music_timing.c
    src/hyper_audio.c
    src/imgproc/canny_edge.c
    src/mediapipe/face_surface.c
    src/llm/tokenizer.c
    vendor/kissfft/kiss_fftr.c
  )
  set_source_files_properties(
    ${HYPERSHADER_MSVC_C_SOURCES}
    PROPERTIES COMPILE_OPTIONS "/std:c17;/experimental:c11atomics"
  )

  target_compile_options(
    ${CMAKE_PROJECT_NAME}
    PRIVATE
      /wd4267
  )

  if(TARGET plugin-support)
    target_compile_options(
      plugin-support
      PRIVATE
        /wd4267
    )
  endif()
endif()

find_package(Threads REQUIRED)
target_link_libraries(${CMAKE_PROJECT_NAME} PRIVATE Threads::Threads)

if(OS_LINUX)
  find_package(X11 QUIET)
  if(X11_FOUND)
    message(STATUS "X11 found — enabling global cursor support")
    target_include_directories(${CMAKE_PROJECT_NAME} PRIVATE ${X11_INCLUDE_DIR})
    target_link_libraries(${CMAKE_PROJECT_NAME} PRIVATE ${X11_LIBRARIES})
  else()
    message(STATUS "X11 not found — global cursor support disabled")
  endif()
endif()

if(OS_LINUX)
  # The Linux Milkdrop catalog is an ordinary source feature, not an opt-in.
  find_package(CURL REQUIRED)
else()
  find_package(CURL QUIET)
endif()
if(CURL_FOUND)
  message(STATUS "libcurl found — enabling URL import")
  target_include_directories(${CMAKE_PROJECT_NAME} PRIVATE ${CURL_INCLUDE_DIRS})
  target_link_libraries(${CMAKE_PROJECT_NAME} PRIVATE ${CURL_LIBRARIES})
  target_compile_definitions(${CMAKE_PROJECT_NAME} PRIVATE HAVE_LIBCURL)
else()
  message(STATUS "libcurl not found — URL import disabled")
endif()

if(ENABLE_FRONTEND_API)
  find_package(obs-frontend-api REQUIRED)
  target_link_libraries(${CMAKE_PROJECT_NAME} PRIVATE OBS::obs-frontend-api)

  set(OBS_FRONTEND_API_COMPAT_ALIAS "")
  foreach(_config RELWITHDEBINFO RELEASE DEBUG MINSIZEREL)
    get_target_property(_frontend_api_location OBS::obs-frontend-api IMPORTED_LOCATION_${_config})
    if(_frontend_api_location)
      set(OBS_FRONTEND_API_COMPAT_ALIAS "${_frontend_api_location}")
      break()
    endif()
  endforeach()

  if(NOT OBS_FRONTEND_API_COMPAT_ALIAS)
    get_target_property(OBS_FRONTEND_API_COMPAT_ALIAS OBS::obs-frontend-api IMPORTED_LOCATION)
  endif()
endif()

if(ENABLE_QT)
  find_package(Qt6 COMPONENTS Widgets QUIET)
  if(NOT Qt6_FOUND)
    message(FATAL_ERROR "ENABLE_QT is ON, but Qt6 was not found")
  endif()

  target_sources(
    ${CMAKE_PROJECT_NAME}
    PRIVATE
      src/ui/shader_builder_dock.cpp
      src/ui/type_studio.cpp
      src/ui/shader_builder_dock.hpp
      src/ui/shader_performance_model.hpp
      src/ui/shader_performance_panel.hpp
  )

  target_link_libraries(
    ${CMAKE_PROJECT_NAME}
    PRIVATE
      Qt6::Widgets
  )

  set_target_properties(${CMAKE_PROJECT_NAME} PROPERTIES AUTOMOC ON AUTOUIC ON AUTORCC ON)
  target_compile_definitions(${CMAKE_PROJECT_NAME} PRIVATE HAVE_SHADER_BUILDER_DOCK)
  if(HYPERSHADER_NATIVE_GRAPH)
    include(FetchContent)
    # This optional dependency is isolated from the render-only build.
    set(BUILD_TESTING OFF)
    set(BUILD_EXAMPLES OFF)
    set(BUILD_DOCS OFF)
    set(BUILD_SHARED_LIBS OFF)
    set(USE_QT6 ON)
    FetchContent_Declare(qtnodes
      GIT_REPOSITORY https://github.com/paceholder/nodeeditor.git
      GIT_TAG d76d1ba072b06ff6170a0764fea64739dabe0df8
      EXCLUDE_FROM_ALL)
    FetchContent_MakeAvailable(qtnodes)
    set_target_properties(QtNodes PROPERTIES POSITION_INDEPENDENT_CODE ON COMPILE_WARNING_AS_ERROR OFF)
    target_sources(${CMAKE_PROJECT_NAME} PRIVATE src/ui/native_graph_panel.cpp src/ui/native_graph_panel.hpp src/ui/native_graph_preview.hpp src/ui/native_particle_panel.cpp src/ui/native_particle_panel.hpp src/ui/native_pipeline_panel.cpp src/ui/native_pipeline_panel.hpp src/ui/native_graph_resources.qrc)
    target_link_libraries(${CMAKE_PROJECT_NAME} PRIVATE QtNodes::QtNodes)
    target_compile_definitions(${CMAKE_PROJECT_NAME} PRIVATE HS_NATIVE_GRAPH=1)
  endif()

endif()

set(ONNXRUNTIME_FOUND FALSE)
set(ENABLE_ONNX_RUNTIME FALSE)

if(USE_ONNX_RUNTIME OR AUTO_ENABLE_ONNX_RUNTIME)
  set(ONNXRUNTIME_FOUND FALSE)
  find_package(PkgConfig QUIET)
  if(PKG_CONFIG_FOUND)
    pkg_check_modules(ONNXRUNTIME_PKG QUIET libonnxruntime)
    if(ONNXRUNTIME_PKG_FOUND)
      set(ONNXRUNTIME_FOUND TRUE)
      target_include_directories(${CMAKE_PROJECT_NAME} PRIVATE ${ONNXRUNTIME_PKG_INCLUDE_DIRS})
      target_link_directories(${CMAKE_PROJECT_NAME} PRIVATE ${ONNXRUNTIME_PKG_LIBRARY_DIRS})
      target_link_libraries(${CMAKE_PROJECT_NAME} PRIVATE ${ONNXRUNTIME_PKG_LIBRARIES})
    endif()
  endif()

  if(NOT ONNXRUNTIME_FOUND)
    find_library(
      ONNXRUNTIME_LIB
      NAMES onnxruntime
      PATHS /usr/lib /usr/local/lib /opt/onnxruntime/lib
      PATH_SUFFIXES lib
    )
    find_path(
      ONNXRUNTIME_INCLUDE
      NAMES onnxruntime_cxx_api.h
      PATHS /usr/include/onnxruntime /usr/local/include/onnxruntime /opt/onnxruntime/include
      PATH_SUFFIXES include
    )

    if(ONNXRUNTIME_LIB AND ONNXRUNTIME_INCLUDE)
      set(ONNXRUNTIME_FOUND TRUE)
      target_include_directories(${CMAKE_PROJECT_NAME} PRIVATE ${ONNXRUNTIME_INCLUDE})
      target_link_libraries(${CMAKE_PROJECT_NAME} PRIVATE ${ONNXRUNTIME_LIB})
    endif()
  endif()

  if(ONNXRUNTIME_FOUND)
    set(ENABLE_ONNX_RUNTIME TRUE)
  elseif(USE_ONNX_RUNTIME)
    message(FATAL_ERROR "USE_ONNX_RUNTIME is ON but ONNX Runtime was not found. Real MediaPipe inference requires explicit ONNXRUNTIME_INCLUDE and ONNXRUNTIME_LIB or a valid libonnxruntime package.")
  endif()
endif()

if(ENABLE_ONNX_RUNTIME)
  message(STATUS "ONNX Runtime found — enabling real MediaPipe inference")
  target_compile_definitions(${CMAKE_PROJECT_NAME} PRIVATE USE_ONNX_RUNTIME USE_ONNX_MEDIAPIPE)
endif()

if(USE_LITERT)
  if(NOT DEFINED LITERT_SDK_ROOT)
    set(LITERT_SDK_ROOT "" CACHE PATH "Path to the litert_cc_sdk directory (contains CMakeLists.txt and libLiteRt.so)")
  endif()

  if(NOT LITERT_SDK_ROOT OR NOT EXISTS "${LITERT_SDK_ROOT}/CMakeLists.txt")
    message(FATAL_ERROR "USE_LITERT is ON but LITERT_SDK_ROOT is not set to a valid litert_cc_sdk directory. Download from https://github.com/google-ai-edge/LiteRT/releases/download/v2.1.6/litert_cc_sdk.zip and pass -DLITERT_SDK_ROOT=<path>.")
  endif()

  if(NOT DEFINED LITERT_RUNTIME_DIR)
    set(LITERT_RUNTIME_DIR "${LITERT_SDK_ROOT}" CACHE PATH "Directory containing libLiteRt.so")
  endif()

  if(NOT EXISTS "${LITERT_RUNTIME_DIR}/libLiteRt.so")
    message(FATAL_ERROR "USE_LITERT is ON but libLiteRt.so was not found in LITERT_RUNTIME_DIR=${LITERT_RUNTIME_DIR}. Download it from https://storage.googleapis.com/litert/binaries/2.1.6/linux_x86_64/libLiteRt.so")
  endif()

  message(STATUS "LiteRT 2.x found — enabling CompiledModel API (SDK: ${LITERT_SDK_ROOT})")
  target_compile_definitions(${CMAKE_PROJECT_NAME} PRIVATE USE_LITERT)
  # The litert/c headers include a generated build_config.h; produce it here
  # (the SDK normally does this inside its own add_subdirectory, which we
  # bypass to avoid building its abseil/flatbuffers dependency tree).
  set(LITERT_GENERATED_INCLUDE_DIR "${CMAKE_BINARY_DIR}/include")
  configure_file(
    "${LITERT_SDK_ROOT}/litert/build_common/build_config.h.in"
    "${LITERT_GENERATED_INCLUDE_DIR}/litert/build_common/build_config.h"
  )
  target_include_directories(${CMAKE_PROJECT_NAME} SYSTEM PRIVATE
    ${LITERT_SDK_ROOT}
    ${LITERT_GENERATED_INCLUDE_DIR}
  )
  target_link_libraries(${CMAKE_PROJECT_NAME} PRIVATE "${LITERT_RUNTIME_DIR}/libLiteRt.so")
  # libLiteRt.so installs beside the plugin, so $ORIGIN resolves it at runtime.
  set_target_properties(
    ${CMAKE_PROJECT_NAME}
    PROPERTIES
      INSTALL_RPATH "$ORIGIN"
      BUILD_WITH_INSTALL_RPATH ON
  )
  install(FILES "${LITERT_RUNTIME_DIR}/libLiteRt.so" DESTINATION ${OBS_PLUGIN_DESTINATION})
endif()

if(OS_MACOS OR OS_WINDOWS)
  set_target_properties_plugin(${CMAKE_PROJECT_NAME} PROPERTIES OUTPUT_NAME ${_name})
else()
  set_target_properties(
    ${CMAKE_PROJECT_NAME}
    PROPERTIES
      VERSION ${PLUGIN_VERSION}
      SOVERSION ${PLUGIN_VERSION_MAJOR}
      PREFIX ""
      OUTPUT_NAME ${_name}
      # OBS 32 loads bin/64bit, while OBS 33 loads the plugin-root copy.
      # Both layouts share bundled ONNX/LiteRT runtime libraries in bin/64bit.
      # Keep the root copy loadable without duplicating the libraries or
      # depending on developer-machine absolute paths.
      INSTALL_RPATH "$ORIGIN;$ORIGIN/bin/64bit"
  )

  add_custom_command(
    TARGET ${CMAKE_PROJECT_NAME}
    POST_BUILD
    COMMAND "${CMAKE_COMMAND}" -E make_directory "${CMAKE_CURRENT_BINARY_DIR}/rundir/$<CONFIG>"
    COMMAND
      "${CMAKE_COMMAND}" -E copy_if_different "$<TARGET_FILE:${CMAKE_PROJECT_NAME}>"
      "${CMAKE_CURRENT_BINARY_DIR}/rundir/$<CONFIG>"
    COMMENT "Copy ${CMAKE_PROJECT_NAME} to rundir"
    VERBATIM
  )

  if(NOT DEFINED OBS_PLUGIN_DESTINATION)
    set(OBS_PLUGIN_DESTINATION "bin/64bit")
  endif()

  if(NOT DEFINED OBS_DATA_DESTINATION)
    set(OBS_DATA_DESTINATION "data")
  endif()

  message(STATUS "OBS plugin install destination: ${OBS_PLUGIN_DESTINATION}")
  message(STATUS "OBS data install destination: ${OBS_DATA_DESTINATION}")

  install(
    TARGETS ${CMAKE_PROJECT_NAME}
    LIBRARY DESTINATION ${OBS_PLUGIN_DESTINATION}
    RUNTIME DESTINATION ${OBS_PLUGIN_DESTINATION}
  )

  # OBS 33+ third-party layout loads the module from the plugin root. Keep
  # bin/64bit for OBS 32 and older, and keep both copies synchronized when
  # installing to a per-user/plugin tree.
  if(OBS_PLUGIN_DESTINATION MATCHES "bin[/\\]64bit$")
    set(_hypershader_modern_plugin_destination "${OBS_PLUGIN_DESTINATION}")
    cmake_path(GET _hypershader_modern_plugin_destination PARENT_PATH _hypershader_modern_plugin_destination)
    cmake_path(GET _hypershader_modern_plugin_destination PARENT_PATH _hypershader_modern_plugin_destination)
    if(_hypershader_modern_plugin_destination STREQUAL "")
      set(_hypershader_modern_plugin_destination ".")
    endif()
    install(
      TARGETS ${CMAKE_PROJECT_NAME}
      LIBRARY DESTINATION "${_hypershader_modern_plugin_destination}"
      RUNTIME DESTINATION "${_hypershader_modern_plugin_destination}"
    )
  endif()

  if(ENABLE_FRONTEND_API AND OBS_FRONTEND_API_COMPAT_ALIAS AND EXISTS "${OBS_FRONTEND_API_COMPAT_ALIAS}")
    install(FILES "${OBS_FRONTEND_API_COMPAT_ALIAS}" DESTINATION ${OBS_PLUGIN_DESTINATION} RENAME obs-frontend-api.so)
  endif()

  install(
    DIRECTORY data/
    DESTINATION "${OBS_DATA_DESTINATION}"
    USE_SOURCE_PERMISSIONS
    PATTERN "platform" EXCLUDE
    PATTERN "transitions" EXCLUDE
  )

  if(USE_ONNX_RUNTIME AND ONNXRUNTIME_LIB AND IS_ABSOLUTE "${ONNXRUNTIME_LIB}")
    get_filename_component(ONNXRUNTIME_LIB_DIR "${ONNXRUNTIME_LIB}" DIRECTORY)
    file(
      GLOB
      ONNXRUNTIME_RUNTIME_LIBS
      "${ONNXRUNTIME_LIB_DIR}/libonnxruntime.so*"
      "${ONNXRUNTIME_LIB_DIR}/libonnxruntime_providers_*.so"
    )
    if(ONNXRUNTIME_RUNTIME_LIBS)
      list(REMOVE_DUPLICATES ONNXRUNTIME_RUNTIME_LIBS)
      install(FILES ${ONNXRUNTIME_RUNTIME_LIBS} DESTINATION ${OBS_PLUGIN_DESTINATION})
    endif()
  endif()
endif()
