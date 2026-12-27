# /********************************************\
# **     ____  _____ __
# **    / __ \/ ___// /
# **   / /_/ /\__ \/ /
# **  / ____/___/ / /___
# ** /_/    /____/_____/
# **
# ** Open-Source Programming Language
# ** License: MIT
# ** Maintained by Baseplate2000
# **
# ** Description: The main PSL CMake file.
# **
# \********************************************/

cmake_minimum_required(VERSION 3.20)
project(PSL VERSION 1.0.0 LANGUAGES CXX)

include(GNUInstallDirs)
include(CMakePackageConfigHelpers)
include(CTest)

option(PSL_BUILD_TESTS "Build PSL tests" ON)
option(PSL_WARNINGS_AS_ERRORS "Treat compiler warnings as errors" OFF)

add_library(psl_core
    engine/lexer.cpp
    engine/parser.cpp
    engine/value.cpp
    engine/environment.cpp
    engine/template.cpp
    engine/interpreter.cpp
    runtime/http_server.cpp
)
add_library(PSL::Core ALIAS psl_core)
target_compile_features(psl_core PUBLIC cxx_std_20)
target_include_directories(psl_core
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
        $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>
)
set_target_properties(psl_core PROPERTIES
    CXX_EXTENSIONS OFF
    POSITION_INDEPENDENT_CODE ON
    VERSION ${PROJECT_VERSION}
    SOVERSION 0
)

if(MSVC)
    target_compile_options(psl_core PRIVATE /W4 /permissive-)

    if (PSL_WARNINGS_AS_ERRORS)
        target_compile_options(psl_core PRIVATE /WX)
    endif()

    target_link_libraries(psl_core PUBLIC ws2_32)
else()
    target_compile_options(psl_core PRIVATE -Wall -Wextra -Wpendantic -Wconversion -Wshadow)

    if (PSL_WARNINGS_AS_ERRORS)
        target_compile_options(psl_core PRIVATE -Werror)
    endif()

    find_package(Threads REQUIRED)
    target_link_libraries(psl_core PUBLIC Threads::Threads)
endif()

add_executable(psl cli/main.cpp)
target_compile_features(psl PRIVATE cxx_std_20)
target_link_libraries(psl PRIVATE PSL::Core)
set_target_properties(psl PROPERTIES CXX_EXTENSIONS OFF OUTPUT_NAME psl)

install(TARGETS psl psl_core
    EXPORT PSLTargets
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
    LIBRARY DESTINATION ${CMALE_INSTALL_LIBDIR}
    ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR}
)

install(DIRECTORY include/ DESTINATION ${CMAKE_INSTALL_INCLUDEDIR})
install(FILES README.md LICENSE DESTINATION ${CMAKE_INSTALL_DOCDIR})
install(DIRECTORY examples/ DESTINATION ${CMAKE_INSTALL_DOCDIR}/examples)
install(EXPORT PSLTargets NAMESPACE PSL:: DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/PSL)
configure_package_config_file(
    cmake/PSLConfig.cmake.in
    ${CMAKE_CURRENT_BINARY_DIR}/PSLConfig.cmake
    INSTALL_DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/PSL
)
write_basic_package_version_file(
    ${CMAKE_CURRENT_BINARY_DIR}/PSLConfigVersion.cmake
    VERSION ${PROJECT_VERSION}
    COMPATIBILITY SameMajorVersion
)
install(FILES
    ${CMAKE_CURRENT_BINARY_DIR}/PSLConfig.cmake
    ${CMAKE_CURRENT_BINARY_DIR}/PSLConfigVersion.cmake
    DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/PSL
)

if(PSL_BUILD_TESTS)
    add_executable(psl_tests tests/test_main.cpp)
    target_compile_features(psl_tests PRIVATE cxx_std_20)
    target_link_libraries(psl_tests PRIVATE PSL::Core)
    add_test(NAME psl_tests COMMAND psl_tests)
endif()

set(CPACK_PACKAGE_NAME "psl")
set(CPACK_PACKAGE_VENDOR "Baseplate2000")
set(CPACK_DESCRIPTION_SUMMARY "PSL Scripting Language runtime and command-line tools")
set(CPACK_PACKAGE_VERSION ${PROJECT_VERSION})
set(CPACK_PACKAGE_CONTACT "@baseplate.mp3 (DISCORD)")
set(CPACK_RESOURCE_FILE_LICENSE "${CMAKE_CURRENT_SOURCE_DIR}/LICENSE")
set(CPACK_PACKAGE_FILE_NAME "psl-${PROJECT_VERSION}-${CMAKE_SYSTEM_NAME}")
set(CPACK_GENERATOR "TGZ;ZIP")
set(CPACK_DEBIAN_PACKAGE_MAINTAINER "Baseplate2000")
include(CPack)

message(STATUS "Configuring PSL ${PROJECT_VERSION}")
