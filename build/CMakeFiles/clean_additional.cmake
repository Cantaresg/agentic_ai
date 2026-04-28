# Additional clean files
cmake_minimum_required(VERSION 3.16)

if("${CONFIG}" STREQUAL "" OR "${CONFIG}" STREQUAL "Release")
  file(REMOVE_RECURSE
  "CMakeFiles\\agentic_ai_gui_autogen.dir\\AutogenUsed.txt"
  "CMakeFiles\\agentic_ai_gui_autogen.dir\\ParseCache.txt"
  "agentic_ai_gui_autogen"
  )
endif()
