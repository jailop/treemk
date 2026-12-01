add_library(treemk_editor_model STATIC
  ui/editor/TextBuffer.cpp
)
target_include_directories(treemk_editor_model PUBLIC
  ${CMAKE_CURRENT_SOURCE_DIR} ${CMAKE_SOURCE_DIR}/include)
target_compile_features(treemk_editor_model PUBLIC cxx_std_17)
target_sources(treemk_editor_model PRIVATE ui/editor/Layout.cpp)

# NOTE: ui/editor/MarkdownView (S1.5) lives in tools/drafts until finalized.
# It is a wx widget and will belong to the treemk target, not this
# toolkit-free model library.
