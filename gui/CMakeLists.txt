set(CMAKE_AUTOMOC ON)

add_executable(dater-gui
  main.cpp
  main_window.cpp
  audit_model.cpp
  status_delegate.cpp
  details_panel.cpp
  empty_state.cpp
  icon_loader.cpp
  progress_panel.cpp
  settings_page.cpp
)

target_include_directories(dater-gui PRIVATE
  ${CMAKE_CURRENT_SOURCE_DIR}
  ${PROJECT_SOURCE_DIR}/include
)
target_link_libraries(dater-gui PRIVATE dater_static Qt6::Widgets Qt6::Concurrent Qt6::Svg)
set_target_properties(dater-gui PROPERTIES OUTPUT_NAME "dater-gui")
dater_warnings(dater-gui)

# Skin and icon assets stay as runtime data next to the executable instead of
# being compiled into a Qt resource. That is the seed of the future .orskin
# system and keeps the Lucide SVGs replaceable without a rebuild.
add_custom_command(TARGET dater-gui POST_BUILD
  COMMAND ${CMAKE_COMMAND} -E make_directory
          "$<TARGET_FILE_DIR:dater-gui>/skins"
  COMMAND ${CMAKE_COMMAND} -E copy_directory
          "${PROJECT_SOURCE_DIR}/skins"
          "$<TARGET_FILE_DIR:dater-gui>/skins"
  COMMAND ${CMAKE_COMMAND} -E make_directory
          "$<TARGET_FILE_DIR:dater-gui>/assets"
  COMMAND ${CMAKE_COMMAND} -E copy_directory
          "${PROJECT_SOURCE_DIR}/assets"
          "$<TARGET_FILE_DIR:dater-gui>/assets"
)

install(TARGETS dater-gui RUNTIME DESTINATION bin)
install(DIRECTORY ${PROJECT_SOURCE_DIR}/skins
        DESTINATION bin)
install(DIRECTORY ${PROJECT_SOURCE_DIR}/assets
        DESTINATION bin)
