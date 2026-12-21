cmake_minimum_required(VERSION 3.21)
project(Ambon VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)

find_package(Qt6 6.5 REQUIRED COMPONENTS Core Gui Quick QuickControls2 Multimedia ShaderTools Test)
find_package(Protobuf REQUIRED)
qt_standard_project_setup(REQUIRES 6.5)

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
add_library(ambon_core STATIC ${CORE_SOURCES})
target_include_directories(ambon_core PUBLIC src/core)
target_link_libraries(ambon_core PUBLIC rvproto Qt6::Core Qt6::Gui)

file(GLOB APP_SOURCES CONFIGURE_DEPENDS src/app/*.cpp src/app/*.h)
file(GLOB_RECURSE QML_FILES RELATIVE ${CMAKE_SOURCE_DIR} CONFIGURE_DEPENDS src/qml/*.qml)
set_source_files_properties(src/qml/Theme.qml PROPERTIES QT_QML_SINGLETON_TYPE TRUE)
qt_add_executable(ambon src/main.cpp ${APP_SOURCES})
qt_add_qml_module(ambon URI Ambon VERSION 1.0 QML_FILES ${QML_FILES} NO_RESOURCE_TARGET_PATH)
qt_add_shaders(ambon "ambon_shaders" PREFIX "/ambon/shaders" BASE src/shaders FILES src/shaders/output.frag)
target_include_directories(ambon PRIVATE src/app)
target_link_libraries(ambon PRIVATE ambon_core Qt6::Quick Qt6::QuickControls2 Qt6::Multimedia)
find_package(ZLIB REQUIRED)
target_link_libraries(ambon PRIVATE ZLIB::ZLIB)
set_target_properties(ambon PROPERTIES WIN32_EXECUTABLE ON MACOSX_BUNDLE ON)

enable_testing()
add_executable(test_core tests/test_core.cpp)
target_link_libraries(test_core PRIVATE ambon_core Qt6::Test)
target_compile_definitions(test_core PRIVATE FIXTURES="${CMAKE_SOURCE_DIR}/tests/fixtures")
add_test(NAME core COMMAND test_core)

# library/import/export/bible/reflow tests: builds the app sources (no QML module) against fixtures
add_executable(test_library tests/test_library.cpp ${APP_SOURCES})
target_include_directories(test_library PRIVATE src/app)
target_link_libraries(test_library PRIVATE ambon_core Qt6::Quick Qt6::QuickControls2 Qt6::Multimedia Qt6::Test ZLIB::ZLIB)
target_compile_definitions(test_library PRIVATE FIXTURES="${CMAKE_SOURCE_DIR}/tests/fixtures")
add_test(NAME library COMMAND test_library)

# presentation editor operations (EditorOps) on a fixture copy
add_executable(test_editor tests/test_editor.cpp src/app/editorops.cpp src/app/docstore.cpp src/app/transitions.cpp)
target_include_directories(test_editor PRIVATE src/app)
target_link_libraries(test_editor PRIVATE ambon_core Qt6::Quick Qt6::Test)
target_compile_definitions(test_editor PRIVATE QML_DIR="${CMAKE_SOURCE_DIR}/src/qml" FIXTURES="${CMAKE_SOURCE_DIR}/tests/fixtures")
add_test(NAME editor COMMAND test_editor)
set_tests_properties(editor PROPERTIES ENVIRONMENT QT_QPA_PLATFORM=offscreen)

# output system: screens/looks/masks/stage-layout config round trip, transitions, stage layouts
add_executable(test_outputs tests/test_outputs.cpp ${APP_SOURCES})
target_include_directories(test_outputs PRIVATE src/app)
target_link_libraries(test_outputs PRIVATE ambon_core Qt6::Quick Qt6::QuickControls2 Qt6::Multimedia Qt6::Test ZLIB::ZLIB)
target_compile_definitions(test_outputs PRIVATE FIXTURES="${CMAKE_SOURCE_DIR}/tests/fixtures")
add_test(NAME outputs COMMAND test_outputs)
set_tests_properties(outputs PROPERTIES ENVIRONMENT QT_QPA_PLATFORM=offscreen)

# show controls: timers, messages, props, macros, action engine, clear groups, calendar
add_executable(test_controls tests/test_controls.cpp ${APP_SOURCES})
target_include_directories(test_controls PRIVATE src/app)
target_link_libraries(test_controls PRIVATE ambon_core Qt6::Quick Qt6::QuickControls2 Qt6::Multimedia Qt6::Test ZLIB::ZLIB)
add_test(NAME controls COMMAND test_controls)
