add_subdirectory(vendor)

add_executable(test_smoke
  unit/test_smoke.cpp
)
target_link_libraries(test_smoke PRIVATE treemk_core doctest_with_main)


add_test(NAME Smoke COMMAND test_smoke)

add_executable(test_headless
  unit/test_headless.cpp
)
target_link_libraries(test_headless PRIVATE treemk_core ${wxWidgets_LIBRARIES} doctest_with_main)
target_compile_definitions(test_headless PRIVATE TESTDATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/data")
add_test(NAME Headless COMMAND test_headless)
set_tests_properties(Headless PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=")

add_executable(test_core_markdown unit/test_core_markdown.cpp)
target_link_libraries(test_core_markdown PRIVATE treemk_core doctest_with_main)
add_test(NAME CoreMarkdown COMMAND test_core_markdown)

add_executable(test_core_fileutils unit/test_core_fileutils.cpp)
target_link_libraries(test_core_fileutils PRIVATE treemk_core doctest_with_main)
add_test(NAME CoreFileutils COMMAND test_core_fileutils)

add_executable(test_textbuffer unit/test_textbuffer.cpp)
target_link_libraries(test_textbuffer PRIVATE treemk_editor_model doctest_with_main)
add_test(NAME TextBuffer COMMAND test_textbuffer)

add_executable(test_layout unit/test_layout.cpp)
target_link_libraries(test_layout PRIVATE treemk_editor_model doctest_with_main)
add_test(NAME Layout COMMAND test_layout)

add_executable(test_links unit/test_links.cpp)
target_link_libraries(test_links PRIVATE treemk_core doctest_with_main)
add_test(NAME Links COMMAND test_links)

add_executable(test_fuzzy unit/test_fuzzy.cpp)
target_link_libraries(test_fuzzy PRIVATE treemk_core doctest_with_main)
add_test(NAME Fuzzy COMMAND test_fuzzy)

add_executable(test_search unit/test_search.cpp)
target_link_libraries(test_search PRIVATE treemk_core doctest_with_main)
add_test(NAME Search COMMAND test_search)

add_executable(test_history unit/test_history.cpp)
target_link_libraries(test_history PRIVATE treemk_core doctest_with_main)
add_test(NAME History COMMAND test_history)

add_executable(test_model_golden unit/test_model_golden.cpp)
target_link_libraries(test_model_golden PRIVATE treemk_core doctest_with_main)
target_compile_definitions(test_model_golden PRIVATE
  GOLDEN_DIR="${CMAKE_CURRENT_SOURCE_DIR}/golden")
add_test(NAME ModelGolden COMMAND test_model_golden)

add_executable(test_tables_images unit/test_tables_images.cpp)
target_link_libraries(test_tables_images PRIVATE treemk_core doctest_with_main)
add_test(NAME TablesImages COMMAND test_tables_images)

add_executable(test_prerender unit/test_prerender.cpp)
target_link_libraries(test_prerender PRIVATE treemk_core doctest_with_main)
add_test(NAME Prerender COMMAND test_prerender)

add_executable(test_ai unit/test_ai.cpp)
target_link_libraries(test_ai PRIVATE treemk_core doctest_with_main)
add_test(NAME AI COMMAND test_ai)

add_executable(test_backlinks unit/test_backlinks.cpp)
target_link_libraries(test_backlinks PRIVATE treemk_core doctest_with_main)
add_test(NAME Backlinks COMMAND test_backlinks)

add_executable(test_predict unit/test_predict.cpp)
target_link_libraries(test_predict PRIVATE treemk_core doctest_with_main)
add_test(NAME Predict COMMAND test_predict)

add_executable(test_export unit/test_export.cpp)
target_link_libraries(test_export PRIVATE treemk_core doctest_with_main)
add_test(NAME ExportArgs COMMAND test_export)

add_executable(test_export_golden unit/test_export_golden.cpp)
target_link_libraries(test_export_golden PRIVATE treemk_core doctest_with_main)
target_compile_definitions(test_export_golden PRIVATE
  BASELINE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/baselines/export")
add_test(NAME ExportGolden COMMAND test_export_golden)

add_executable(test_datetime unit/test_datetime.cpp)
target_link_libraries(test_datetime PRIVATE treemk_core doctest_with_main)
add_test(NAME DateTime COMMAND test_datetime)

add_executable(test_importqt unit/test_importqt.cpp)
target_link_libraries(test_importqt PRIVATE treemk_core doctest_with_main)
add_test(NAME ImportQt COMMAND test_importqt)
