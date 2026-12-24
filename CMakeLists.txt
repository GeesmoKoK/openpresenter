cmake_minimum_required(VERSION 3.21)
project(OpenPresenter VERSION 0.2.5 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

set(OpenGL_GL_PREFERENCE LEGACY)   # libGL, which every system has; a copy of libOpenGL would not match its driver
find_package(Qt6 6.9 REQUIRED COMPONENTS Core Gui Network Quick QuickControls2 Multimedia ShaderTools Test)
option(OPENPRESENTER_BUNDLED_PROTOBUF "Download and link a static Protocol Buffers instead of the system's" OFF)
option(OPENPRESENTER_DEPLOY "Make 'cmake --install' copy Qt next to the program (release packages)" OFF)
if(OPENPRESENTER_BUNDLED_PROTOBUF)
  include(FetchContent)
  set(protobuf_BUILD_TESTS OFF CACHE BOOL "" FORCE)
  set(protobuf_INSTALL OFF CACHE BOOL "" FORCE)
  set(protobuf_WITH_ZLIB OFF CACHE BOOL "" FORCE)
  set(protobuf_MSVC_STATIC_RUNTIME OFF CACHE BOOL "" FORCE)
  FetchContent_Declare(protobuf GIT_REPOSITORY https://github.com/protocolbuffers/protobuf.git
    GIT_TAG f0dc78d7e6e331b8c6bb2d5283e06aa26883ca7c GIT_SUBMODULES "")   # v21.12, the last one without Abseil
  FetchContent_MakeAvailable(protobuf)
else()
  find_package(Protobuf REQUIRED)
endif()
# ProPresenter 22 workspaces are Loro documents in SQLite: a small Rust library reads them (third_party/lorojson)
find_program(CARGO_EXECUTABLE cargo HINTS "$ENV{CARGO_HOME}/bin" "$ENV{HOME}/.cargo/bin" "$ENV{USERPROFILE}/.cargo/bin")
find_package(Qt6 QUIET OPTIONAL_COMPONENTS Sql)
if(CARGO_EXECUTABLE AND TARGET Qt6::Sql)
  set(pp22_default ON)
else()
  set(pp22_default OFF)
endif()
option(OPENPRESENTER_PP22 "Import ProPresenter 22 workspaces (needs cargo and Qt Sql)" ${pp22_default})
if(OPENPRESENTER_PP22 AND NOT (CARGO_EXECUTABLE AND TARGET Qt6::Sql))
  message(FATAL_ERROR "OPENPRESENTER_PP22 needs cargo and Qt Sql")
endif()
message(STATUS "Import of ProPresenter 22 workspaces: ${OPENPRESENTER_PP22}")
set(CMAKE_AUTOMOC ON)
qt_standard_project_setup(REQUIRES 6.8)

# ProPresenter file schemas (subset needed for documents, playlists and workspace config)
set(PROTO_NAMES
  presentation playlist propresenter propDocument proworkspace stage macros messages timers
  proAudienceLook proMask proscreen calendar labels groups clearGroups keymapping template
  testPattern library action applicationInfo background color contentProvider cue customOptions
  effects hotKey intRange musicKeyScale rvtimestamp url uuid planningCenter audio digitalAudio
  input recording collectionElementType slide templateIdentification graphicsData screens font
  layers propSlide presentationSlide version alphaType alignmentGuide fileProperties)
list(TRANSFORM PROTO_NAMES PREPEND ${CMAKE_SOURCE_DIR}/proto/ OUTPUT_VARIABLE PROTO_FILES)
list(TRANSFORM PROTO_FILES APPEND .proto)

set(PROTO_OUT ${CMAKE_BINARY_DIR}/proto)
file(MAKE_DIRECTORY ${PROTO_OUT})
set(PROTO_SRCS)
foreach(n ${PROTO_NAMES})
  list(APPEND PROTO_SRCS ${PROTO_OUT}/${n}.pb.cc ${PROTO_OUT}/${n}.pb.h)
endforeach()
add_custom_command(OUTPUT ${PROTO_SRCS}
  COMMAND protobuf::protoc -I${CMAKE_SOURCE_DIR}/proto --cpp_out=${PROTO_OUT} ${PROTO_FILES}
  DEPENDS ${PROTO_FILES} COMMENT "Generating ProPresenter protobuf code")
add_library(rvproto STATIC ${PROTO_SRCS})
target_include_directories(rvproto PUBLIC ${CMAKE_BINARY_DIR}/proto ${Protobuf_INCLUDE_DIRS})
target_link_libraries(rvproto PUBLIC protobuf::libprotobuf)
if(MSVC)
  target_compile_options(rvproto PRIVATE /w)
else()
  target_compile_options(rvproto PRIVATE -w)
endif()

file(GLOB CORE_SOURCES CONFIGURE_DEPENDS src/core/*.cpp src/core/*.h)
add_library(openpresenter_core STATIC ${CORE_SOURCES})
target_include_directories(openpresenter_core PUBLIC src/core)
target_link_libraries(openpresenter_core PUBLIC rvproto Qt6::Core Qt6::Gui)

file(GLOB APP_SOURCES CONFIGURE_DEPENDS src/app/*.cpp src/app/*.h)
file(GLOB_RECURSE QML_FILES RELATIVE ${CMAKE_SOURCE_DIR} CONFIGURE_DEPENDS src/qml/*.qml)
set_source_files_properties(src/qml/Theme.qml PROPERTIES QT_QML_SINGLETON_TYPE TRUE)
# Everything except main() is a library, so the end-to-end tests drive the same application code and QML.
qt_add_library(openpresenter_app STATIC ${APP_SOURCES})
qt_add_qml_module(openpresenter_app URI OpenPresenter VERSION 1.0 QML_FILES ${QML_FILES} RESOURCES src/fonts/HankenGrotesk-wght.ttf NO_PLUGIN OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/OpenPresenter)
qt_add_shaders(openpresenter_app "openpresenter_shaders" PREFIX "/openpresenter/shaders" BASE src/shaders FILES src/shaders/output.frag src/shaders/mediafx.frag src/shaders/transition.frag)
file(GLOB BACKGROUND_SHADERS CONFIGURE_DEPENDS src/shaders/backgrounds/*.frag)
qt_add_shaders(openpresenter_app "openpresenter_backgrounds" GLSL "300es,150" PREFIX "/openpresenter/shaders" BASE src/shaders FILES ${BACKGROUND_SHADERS})
find_package(ZLIB REQUIRED)
target_include_directories(openpresenter_app PUBLIC src/app)
target_compile_definitions(openpresenter_app PUBLIC OPENPRESENTER_VERSION="${PROJECT_VERSION}")
target_link_libraries(openpresenter_app PUBLIC openpresenter_core Qt6::Network Qt6::Quick Qt6::QuickControls2 Qt6::Multimedia ZLIB::ZLIB)

if(OPENPRESENTER_PP22)
  # always optimized: the C++ configurations share it. On Windows it uses the DLL runtime (/MD), like Qt.
  set(CARGO_OUT ${CMAKE_BINARY_DIR}/cargo)
  if(MSVC)
    set(CARGO_TARGET x86_64-pc-windows-msvc)
    set(LOROJSON_LIB ${CARGO_OUT}/${CARGO_TARGET}/release/lorojson.lib)
    set(CARGO_ARGS --target ${CARGO_TARGET})
    set(LOROJSON_SYSTEM kernel32 ntdll userenv ws2_32 dbghelp bcrypt synchronization)
  else()
    set(LOROJSON_LIB ${CARGO_OUT}/release/liblorojson.a)
    set(LOROJSON_SYSTEM Threads::Threads ${CMAKE_DL_LIBS})
    if(NOT APPLE)
      list(APPEND LOROJSON_SYSTEM m)
    endif()
    find_package(Threads REQUIRED)
  endif()
  set(LOROJSON_DIR ${CMAKE_SOURCE_DIR}/third_party/lorojson)
  add_custom_command(OUTPUT ${LOROJSON_LIB}
    COMMAND ${CARGO_EXECUTABLE} rustc --release --locked --lib --crate-type staticlib --jobs 4 --manifest-path ${LOROJSON_DIR}/Cargo.toml --target-dir ${CARGO_OUT} ${CARGO_ARGS}
    COMMAND ${CMAKE_COMMAND} -E touch ${LOROJSON_LIB}
    DEPENDS ${LOROJSON_DIR}/src/lib.rs ${LOROJSON_DIR}/Cargo.toml ${LOROJSON_DIR}/Cargo.lock
    COMMENT "Building the Loro reader (cargo)" VERBATIM)
  add_custom_target(lorojson_build DEPENDS ${LOROJSON_LIB})
  add_library(lorojson STATIC IMPORTED)
  set_target_properties(lorojson PROPERTIES IMPORTED_LOCATION ${LOROJSON_LIB} INTERFACE_INCLUDE_DIRECTORIES ${LOROJSON_DIR}
    INTERFACE_LINK_LIBRARIES "${LOROJSON_SYSTEM}")
  add_dependencies(lorojson lorojson_build)
  add_dependencies(openpresenter_app lorojson_build)
  target_link_libraries(openpresenter_app PUBLIC lorojson Qt6::Sql)
  target_compile_definitions(openpresenter_app PUBLIC OPENPRESENTER_PP22)
endif()

qt_add_executable(openpresenter src/main.cpp)
qt_add_resources(openpresenter "icon" PREFIX "/openpresenter" BASE src FILES src/icon.png)
if(WIN32)
  target_sources(openpresenter PRIVATE packaging/windows/openpresenter.rc)
endif()
if(APPLE)
  target_sources(openpresenter PRIVATE packaging/macos/openpresenter.icns)
  set_source_files_properties(packaging/macos/openpresenter.icns PROPERTIES MACOSX_PACKAGE_LOCATION Resources)
  set_target_properties(openpresenter PROPERTIES OUTPUT_NAME OpenPresenter MACOSX_BUNDLE_INFO_PLIST ${CMAKE_SOURCE_DIR}/packaging/macos/Info.plist.in)
endif()
target_link_libraries(openpresenter PRIVATE openpresenter_app)
set_target_properties(openpresenter PROPERTIES WIN32_EXECUTABLE ON MACOSX_BUNDLE ON)

install(TARGETS openpresenter RUNTIME DESTINATION bin BUNDLE DESTINATION .)
if(OPENPRESENTER_DEPLOY)
  set_target_properties(openpresenter PROPERTIES INSTALL_RPATH "$<IF:$<BOOL:${APPLE}>,@executable_path/../Frameworks,$ORIGIN/../lib>")
  qt_generate_deploy_qml_app_script(TARGET openpresenter OUTPUT_SCRIPT deploy_script NO_TRANSLATIONS)
  install(SCRIPT ${deploy_script})
endif()

enable_testing()
add_executable(test_core tests/test_core.cpp)
target_link_libraries(test_core PRIVATE openpresenter_core Qt6::Test)
target_compile_definitions(test_core PRIVATE FIXTURES="${CMAKE_SOURCE_DIR}/tests/fixtures")
add_test(NAME core COMMAND test_core)

# library/import/export/bible/reflow tests against fixtures
add_executable(test_library tests/test_library.cpp)
target_link_libraries(test_library PRIVATE openpresenter_app Qt6::Test)
target_compile_definitions(test_library PRIVATE FIXTURES="${CMAKE_SOURCE_DIR}/tests/fixtures")
add_test(NAME library COMMAND test_library)

# ProPresenter 22 workspaces, on a synthetic one (tests/fixtures/pp22)
if(OPENPRESENTER_PP22)
  add_executable(test_pp22 tests/test_pp22.cpp)
  target_link_libraries(test_pp22 PRIVATE openpresenter_app Qt6::Test)
  target_compile_definitions(test_pp22 PRIVATE FIXTURES="${CMAKE_SOURCE_DIR}/tests/fixtures")
  add_test(NAME pp22 COMMAND test_pp22)
  set_tests_properties(pp22 PROPERTIES ENVIRONMENT QT_QPA_PLATFORM=offscreen)
endif()

# presentation editor operations (EditorOps) on a fixture copy
add_executable(test_editor tests/test_editor.cpp)
target_link_libraries(test_editor PRIVATE openpresenter_app Qt6::Test)
target_compile_definitions(test_editor PRIVATE QML_DIR="${CMAKE_SOURCE_DIR}/src/qml" FIXTURES="${CMAKE_SOURCE_DIR}/tests/fixtures")
add_test(NAME editor COMMAND test_editor)

# output system: screens/looks/masks/stage-layout config round trip, transitions, stage layouts
add_executable(test_outputs tests/test_outputs.cpp)
target_link_libraries(test_outputs PRIVATE openpresenter_app Qt6::Test)
target_compile_definitions(test_outputs PRIVATE FIXTURES="${CMAKE_SOURCE_DIR}/tests/fixtures")
add_test(NAME outputs COMMAND test_outputs)

# show controls: timers, messages, props, macros, action engine, clear groups, calendar
add_executable(test_controls tests/test_controls.cpp)
target_link_libraries(test_controls PRIVATE openpresenter_app Qt6::Test)
add_test(NAME controls COMMAND test_controls)

# end to end: the real main window, driven with clicks and keys on copies of the fixtures
add_executable(test_e2e tests/test_e2e.cpp)
target_link_libraries(test_e2e PRIVATE openpresenter_app Qt6::Test)
target_compile_definitions(test_e2e PRIVATE FIXTURES="${CMAKE_SOURCE_DIR}/tests/fixtures")
add_test(NAME e2e COMMAND test_e2e $<TARGET_FILE:openpresenter>)
set_tests_properties(core library editor outputs controls e2e PROPERTIES ENVIRONMENT QT_QPA_PLATFORM=offscreen TIMEOUT 300)
