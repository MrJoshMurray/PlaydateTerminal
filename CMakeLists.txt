cmake_minimum_required(VERSION 3.14)

if(NOT DEFINED ENV{PLAYDATE_SDK_PATH})
    if(EXISTS "$ENV{HOME}/Developer/PlaydateSDK")
        set(ENV{PLAYDATE_SDK_PATH} "$ENV{HOME}/Developer/PlaydateSDK")
    else()
        message(FATAL_ERROR "PLAYDATE_SDK_PATH environment variable is not set and SDK not found at default location.")
    endif()
endif()

set(SDK $ENV{PLAYDATE_SDK_PATH})

set(CMAKE_C_STANDARD 11)
set(CMAKE_CONFIGURATION_TYPES "Debug;Release")
set(CMAKE_XCODE_GENERATE_SCHEME TRUE)

# Game specifications
set(PLAYDATE_GAME_NAME PlaydateTerminal)
set(PLAYDATE_GAME_DEVICE ${PLAYDATE_GAME_NAME}_DEVICE)
set(PRODUCT ${PLAYDATE_GAME_NAME}.pdx)

project(${PLAYDATE_GAME_NAME} LANGUAGES C ASM)

# Source files
set(SOURCE_FILES
    src/main.c
    src/net_socket.c
    src/telnet.c
    src/vt100.c
    src/teletext.c
    src/render.c
)

if (TOOLCHAIN STREQUAL "armgcc")
    add_executable(${PLAYDATE_GAME_DEVICE} ${SOURCE_FILES})
else()
    add_library(${PLAYDATE_GAME_NAME} SHARED ${SOURCE_FILES})
endif()

include(${SDK}/C_API/buildsupport/playdate_game.cmake)
