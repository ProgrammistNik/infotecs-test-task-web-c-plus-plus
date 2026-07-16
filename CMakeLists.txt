cmake_minimum_required(VERSION 3.20)
project(journal_service CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release)
endif()

find_package(Boost 1.75 REQUIRED COMPONENTS system json)
find_package(PostgreSQL REQUIRED)
find_package(Threads REQUIRED)

add_executable(journal_service
    src/main.cpp
    src/config.cpp
    src/pg_async_connection.cpp
    src/pg_connection_pool.cpp
    src/journal_repository.cpp
    src/http_server.cpp
)

target_include_directories(journal_service PRIVATE
    ${PostgreSQL_INCLUDE_DIRS}
)

target_link_libraries(journal_service PRIVATE
    Boost::system
    Boost::json
    ${PostgreSQL_LIBRARIES}
    Threads::Threads
)

target_compile_definitions(journal_service PRIVATE
    BOOST_ASIO_HAS_CO_AWAIT
)
