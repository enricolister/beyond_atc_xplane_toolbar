cmake_minimum_required(VERSION 3.20)
project(BATC_UI LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# --- 1. Percorso X-Plane 12 SDK ---
set(XPSDK_DIR "${CMAKE_SOURCE_DIR}/xp12-SDK" CACHE PATH "Path to X-Plane 12 SDK")
if(NOT EXISTS "${XPSDK_DIR}/CHeaders/XPLM/XPLMPlugin.h")
    message(FATAL_ERROR "X-Plane SDK non trovato in ${XPSDK_DIR}. Verifica il percorso!")
endif()

# --- 2. Dipendenze automatiche via FetchContent ---
include(FetchContent)

# nlohmann/json (parser JSON header-only)
FetchContent_Declare(
    nlohmann_json
    GIT_REPOSITORY https://github.com/nlohmann/json.git
    GIT_TAG        v3.11.3
)

# IXWebSocket (client WebSocket locale, senza TLS/ZLIB esterni)
set(USE_TLS OFF CACHE BOOL "" FORCE)
set(USE_ZLIB OFF CACHE BOOL "" FORCE)
set(IXWEBSOCKET_INSTALL OFF CACHE BOOL "" FORCE)
FetchContent_Declare(
    ixwebsocket
    GIT_REPOSITORY https://github.com/machinezone/IXWebSocket.git
    GIT_TAG        v11.4.5
)

# Dear ImGui
FetchContent_Declare(
    imgui
    GIT_REPOSITORY https://github.com/ocornut/imgui.git
    GIT_TAG        v1.86
)

# ImgWindow lives in TwinFan/LiveTraffic/Lib/ImgWindow, not in a standalone repository.
FetchContent_Declare(
    imgwindow
    GIT_REPOSITORY https://github.com/TwinFan/LiveTraffic.git
    GIT_TAG        737110ad4c25e2f895a6082c6000e4e5af74908f
)

FetchContent_MakeAvailable(nlohmann_json ixwebsocket imgui)
FetchContent_GetProperties(imgwindow)
if(NOT imgwindow_POPULATED)
    FetchContent_Populate(imgwindow)
endif()

# --- 3. Sorgenti del Plugin + ImGui + ImgWindow ---
file(GLOB_RECURSE PLUGIN_SOURCES CONFIGURE_DEPENDS
    "${CMAKE_SOURCE_DIR}/src/*.cpp"
    "${CMAKE_SOURCE_DIR}/src/*.h"
)

set(IMGUI_SOURCES
    "${imgui_SOURCE_DIR}/imgui.cpp"
    "${imgui_SOURCE_DIR}/imgui_draw.cpp"
    "${imgui_SOURCE_DIR}/imgui_tables.cpp"
    "${imgui_SOURCE_DIR}/imgui_widgets.cpp"
)

file(GLOB IMGWINDOW_SOURCES
    "${imgwindow_SOURCE_DIR}/Lib/ImgWindow/*.cpp"
)

find_package(Threads REQUIRED)

add_library(BATC_UI MODULE
    ${PLUGIN_SOURCES}
    ${IMGUI_SOURCES}
    ${IMGWINDOW_SOURCES}
)

# --- 4. Include Directories ---
target_include_directories(BATC_UI PRIVATE
    "${CMAKE_SOURCE_DIR}/src"
    "${XPSDK_DIR}/CHeaders/XPLM"
    "${XPSDK_DIR}/CHeaders/Widgets"
    "${ixwebsocket_SOURCE_DIR}/ixwebsocket"
    "${imgui_SOURCE_DIR}"
    "${imgwindow_SOURCE_DIR}/Lib/ImgWindow"
    "${imgwindow_SOURCE_DIR}/Lib/OpenGL"
)

# --- 5. Macro obbligatorie X-Plane 12 SDK (Windows x64) ---
target_compile_definitions(BATC_UI PRIVATE
    IBM=1
    APL=0
    LIN=0
    XPLM200=1
    XPLM210=1
    XPLM300=1
    XPLM301=1
    XPLM400=1
    WIN32_LEAN_AND_MEAN
    NOMINMAX
    IMGUI_DISABLE_OBSOLETE_FUNCTIONS
)

# --- 6. Linking librerie X-Plane e Windows ---
target_link_libraries(BATC_UI PRIVATE
    "${XPSDK_DIR}/Libraries/Win/XPLM_64.lib"
    "${XPSDK_DIR}/Libraries/Win/XPWidgets_64.lib"
    ixwebsocket
    nlohmann_json::nlohmann_json
    Threads::Threads
    opengl32
    ws2_32
)

# --- 7. Output esatto: BATC_UI/64/win.xpl ---
set(PLUGIN_OUT_DIR "${CMAKE_BINARY_DIR}/BATC_UI/64")

set_target_properties(BATC_UI PROPERTIES
    PREFIX ""
    OUTPUT_NAME "win"
    SUFFIX ".xpl"
    RUNTIME_OUTPUT_DIRECTORY "${PLUGIN_OUT_DIR}"
    LIBRARY_OUTPUT_DIRECTORY "${PLUGIN_OUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${PLUGIN_OUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${PLUGIN_OUT_DIR}"
    LIBRARY_OUTPUT_DIRECTORY_DEBUG "${PLUGIN_OUT_DIR}"
    LIBRARY_OUTPUT_DIRECTORY_RELEASE "${PLUGIN_OUT_DIR}"
)

# --- 8. Copia automatica nella cartella plugins di X-Plane 12 (Steam) ---
set(XPLANE_DIR "D:/SteamLibrary/steamapps/common/X-Plane 12" CACHE PATH "Cartella root di X-Plane 12")
if(EXISTS "${XPLANE_DIR}/Resources/plugins")
    add_custom_command(TARGET BATC_UI POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E make_directory "${XPLANE_DIR}/Resources/plugins/BATC_UI/64"
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "$<TARGET_FILE:BATC_UI>"
            "${XPLANE_DIR}/Resources/plugins/BATC_UI/64/win.xpl"
        COMMENT "Copia di win.xpl in D:/SteamLibrary/steamapps/common/X-Plane 12/Resources/plugins/BATC_UI/64/..."
    )
endif()
