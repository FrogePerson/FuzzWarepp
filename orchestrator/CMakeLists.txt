cmake_minimum_required(VERSION 3.16)
project(orchestrator LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

if(MSVC)
    add_compile_definitions(_CRT_SECURE_NO_WARNINGS)
endif()

find_package(Drogon CONFIG REQUIRED)

add_executable(orchestrator
    main.cpp
    Controllers/InventoryController.h
    Controllers/InventoryController.cpp
    Services/InventoryService.h
    Services/InventoryService.cpp
    Services/DocsService.cpp
    Controllers/DocsController.cpp
    Controllers/RagController.cpp
)

target_link_libraries(orchestrator PRIVATE Drogon::Drogon)

# Копируем статику рядом с бинарником при сборке (удобно для запуска из VS)
add_custom_command(TARGET orchestrator POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory
    ${CMAKE_CURRENT_SOURCE_DIR}/www
    $<TARGET_FILE_DIR:orchestrator>/www
)