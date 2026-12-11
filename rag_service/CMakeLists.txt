cmake_minimum_required(VERSION 3.16)
project(rag_service LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

if(MSVC)
    add_compile_definitions(_CRT_SECURE_NO_WARNINGS)
        add_compile_options(/utf-8)
    add_compile_definitions(_CRT_SECURE_NO_WARNINGS)
endif()

find_package(Drogon CONFIG REQUIRED)

add_executable(rag_service
    main.cpp
    Controllers/InventoryController.h
    Controllers/InventoryController.cpp
    Services/HardwareInventoryService.h
    Services/HardwareInventoryService.cpp
    Services/AIService.cpp
    Repository/InventoryRepository.cpp
    Services/ChunkingService.cpp
    Services/RagService.cpp
    Repository/RagRepository.cpp
    Controllers/RagController.cpp
)

target_include_directories(rag_service PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(rag_service PRIVATE Drogon::Drogon)