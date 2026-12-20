if(NOT DEFINED SHOT_DIR)
  message(FATAL_ERROR "SHOT_DIR is required")
endif()

foreach(name IN ITEMS
    01-main-results
    02-audit-progress
    03-settings
    04-about
    05-empty-state)
  set(path "${SHOT_DIR}/${name}.png")
  if(NOT EXISTS "${path}")
    message(FATAL_ERROR "Missing GUI screenshot: ${path}")
  endif()
  file(SIZE "${path}" size)
  if(size LESS 1000)
    message(FATAL_ERROR "GUI screenshot is too small: ${path} (${size} bytes)")
  endif()
endforeach()

message(STATUS "All five GUI screenshots are present")
