cmake_minimum_required(VERSION 3.20)
project(asanShell VERSION 1.0.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)
set(CMAKE_INCLUDE_CURRENT_DIR ON)

if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release)
endif()

set(CMAKE_CXX_FLAGS_RELEASE "-O2 -DNDEBUG")

find_package(Qt6 REQUIRED COMPONENTS Widgets Network)
find_package(PkgConfig REQUIRED)
pkg_check_modules(LIBSSH REQUIRED IMPORTED_TARGET libssh)

set(APP_SOURCES
    src/main.cpp

    src/core/Host.cpp
    src/core/Secret.cpp
    src/core/Store.cpp
    src/core/SshSession.cpp
    src/core/SshWorker.cpp
    src/core/SshCheck.cpp
    src/core/SftpClient.cpp
    src/core/Tunnel.cpp

    src/ui/AnsiParser.cpp
    src/ui/TerminalView.cpp
    src/ui/HostDialog.cpp
    src/ui/MainWindow.cpp
    src/ui/FilePanel.cpp
    src/ui/TunnelPanel.cpp
)

set(APP_HEADERS
    src/core/Host.h
    src/core/Secret.h
    src/core/Store.h
    src/core/SshSession.h
    src/core/SshWorker.h
    src/core/SshCheck.h
    src/core/SftpClient.h
    src/core/Tunnel.h

    src/ui/AnsiParser.h
    src/ui/TerminalView.h
    src/ui/HostDialog.h
    src/ui/MainWindow.h
    src/ui/FilePanel.h
    src/ui/TunnelPanel.h
)

add_executable(asanshell WIN32 ${APP_SOURCES} ${APP_HEADERS})

target_include_directories(asanshell PRIVATE src)
target_compile_definitions(asanshell PRIVATE
    ASANSHELL_VERSION="${PROJECT_VERSION}"
    ASANSHELL_VERSION_MAJOR=${PROJECT_VERSION_MAJOR}
    ASANSHELL_VERSION_MINOR=${PROJECT_VERSION_MINOR}
    ASANSHELL_VERSION_PATCH=${PROJECT_VERSION_PATCH}
)
target_link_libraries(asanshell PRIVATE
    Qt6::Widgets
    Qt6::Network
    PkgConfig::LIBSSH
    crypt32
    ws2_32
    winmm
    imm32
)

# 图标与版本信息（资源缺失时自动跳过）
if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/resources/app.rc")
    target_sources(asanshell PRIVATE resources/app.rc)
endif()

install(TARGETS asanshell RUNTIME DESTINATION .)
