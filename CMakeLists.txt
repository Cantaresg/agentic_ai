cmake_minimum_required(VERSION 3.20)
project(agentic_ai_app VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

include(FetchContent)
FetchContent_Declare(
  nlohmann_json
  GIT_REPOSITORY https://github.com/nlohmann/json.git
  GIT_TAG v3.12.0
)
FetchContent_MakeAvailable(nlohmann_json)

add_executable(agentic_ai
    src/main.cpp
    src/app_config.cpp
    src/comfy_client.cpp
    src/job_queue.cpp
    src/prompt_manager.cpp
    src/workflow_repository.cpp
    src/workflow_submit_normalizer.cpp
)

target_include_directories(agentic_ai PRIVATE include)
target_link_libraries(agentic_ai PRIVATE winhttp)
target_link_libraries(agentic_ai PRIVATE nlohmann_json::nlohmann_json)

find_package(Qt6 COMPONENTS Widgets QUIET)
if (Qt6_FOUND)
  add_executable(agentic_ai_gui
      include/gui_main_window.h
      src/gui_main.cpp
      src/gui_main_window.cpp
      src/app_config.cpp
      src/comfy_client.cpp
      src/job_queue.cpp
      src/prompt_manager.cpp
      src/workflow_repository.cpp
      src/workflow_submit_normalizer.cpp
  )

  set_target_properties(agentic_ai_gui PROPERTIES AUTOMOC ON)
  target_include_directories(agentic_ai_gui PRIVATE include)
  target_link_libraries(agentic_ai_gui PRIVATE Qt6::Widgets winhttp nlohmann_json::nlohmann_json)
  target_compile_definitions(agentic_ai_gui PRIVATE AGENTIC_SOURCE_DIR="${CMAKE_SOURCE_DIR}")
endif()

if (MSVC)
  target_compile_options(agentic_ai PRIVATE /W4 /permissive-)
  if (Qt6_FOUND)
    target_compile_options(agentic_ai_gui PRIVATE /W4 /permissive-)
  endif()
else()
  target_compile_options(agentic_ai PRIVATE -Wall -Wextra -Wpedantic)
  if (Qt6_FOUND)
    target_compile_options(agentic_ai_gui PRIVATE -Wall -Wextra -Wpedantic)
  endif()
endif()