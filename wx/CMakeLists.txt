cmake_minimum_required(VERSION 3.20)

project(TreeMk VERSION 0.3.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release CACHE STRING "" FORCE)
endif()

list(APPEND CMAKE_MODULE_PATH "${CMAKE_SOURCE_DIR}/cmake")

option(TREEMK_BUILD_TESTS "Build the test suite" ON)

# --- wxWidgets ------------------------------------------------------------
# Void quirk: gtk3 build may ship only wx-config-gtk3 (see cmake/wxdetect.cmake).
include(wxdetect)
find_package(wxWidgets 3.2 REQUIRED COMPONENTS core base adv aui html)
include(${wxWidgets_USE_FILE})

# --- core: toolkit-free static lib (no wx, no Qt) --------------------------
add_subdirectory(core)

# --- editor model: toolkit-free widget substrate (no wx, no Qt) -------------
add_subdirectory(src)

# --- application -----------------------------------------------------------
add_executable(treemk
  src/main.cpp
  src/app/AppContext.cpp
  src/app/EventBus.cpp
  src/app/Settings.cpp
  src/ui/window/MainWindow.cpp
  src/ui/tree/FileTreePanel.cpp
  src/ui/panels/OutlinePanel.cpp
  src/ui/dialogs/SettingsDialog.cpp
  src/ui/editor/MarkdownView.cpp
  src/ui/theme/ThemeTokens.cpp
)
target_include_directories(treemk PRIVATE src)
target_compile_definitions(treemk PRIVATE
  TREEMK_VERSION="${PROJECT_VERSION}"
  TREEMK_PRERENDER_DIR="${CMAKE_SOURCE_DIR}/tools/prerender")
target_link_libraries(treemk PRIVATE treemk_core treemk_editor_model ${wxWidgets_LIBRARIES})

if(TREEMK_BUILD_TESTS)
  enable_testing()
  add_subdirectory(tests)
endif()
