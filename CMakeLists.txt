cmake_minimum_required(VERSION 3.21)

project(GameRanker VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

find_package(Qt6 6.10 REQUIRED COMPONENTS Core Gui Widgets Network Sql WebEngineWidgets Test)
qt_standard_project_setup()

if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    add_compile_options(-Wall -Wextra -Wpedantic)
endif()

# ---- Core: database, store clients, sync. No widgets, so it's unit-testable. ----
add_library(gameranker_core STATIC
    src/core/StoreGame.h
    src/core/Database.h          src/core/Database.cpp
    src/core/Board.h
    src/core/TitleSearch.h
    src/core/BoardStore.h        src/core/BoardStore.cpp
    src/core/AccountStore.h      src/core/AccountStore.cpp
    src/core/Http.h              src/core/Http.cpp
    src/core/StoreClient.h
    src/core/SteamStore.h        src/core/SteamStore.cpp
    src/core/SteamClient.h       src/core/SteamClient.cpp
    src/core/GogClient.h         src/core/GogClient.cpp
    src/core/Reviews.h           src/core/Reviews.cpp
    src/core/GameDetails.h       src/core/GameDetails.cpp
    src/core/SaveFile.h          src/core/SaveFile.cpp
    src/core/SyncService.h       src/core/SyncService.cpp
)
target_include_directories(gameranker_core PUBLIC src)
target_link_libraries(gameranker_core PUBLIC Qt6::Core Qt6::Network Qt6::Sql)

# ---- Desktop app ----
qt_add_executable(gameranker
    src/main.cpp
    src/ui/MainWindow.h          src/ui/MainWindow.cpp      src/ui/MainWindow.ui
    src/ui/SettingsDialog.ui
    src/ui/Selection.h
    src/ui/SelectionBox.h        src/ui/SelectionBox.cpp
    src/ui/CoverFlow.h           src/ui/CoverFlow.cpp
    src/ui/CoverPainting.h       src/ui/CoverPainting.cpp
    src/ui/DetailView.h          src/ui/DetailView.cpp      src/ui/DetailView.ui
    src/ui/DetailList.h          src/ui/DetailList.cpp
    src/ui/DetailRow.h           src/ui/DetailRow.cpp
    src/ui/PictureBox.h          src/ui/PictureBox.cpp
    src/ui/GroupDialog.h         src/ui/GroupDialog.cpp     src/ui/GroupDialog.ui
    src/ui/RankDialog.h          src/ui/RankDialog.cpp      src/ui/RankDialog.ui
    src/ui/RankScale.h           src/ui/RankScale.cpp
    src/ui/ImageCache.h          src/ui/ImageCache.cpp
    src/ui/LoginWindow.h         src/ui/LoginWindow.cpp
    src/ui/SteamSession.h        src/ui/SteamSession.cpp
    src/ui/StyleSheet.h          src/ui/StyleSheet.cpp
)
target_link_libraries(gameranker PRIVATE gameranker_core Qt6::Widgets Qt6::WebEngineWidgets)

if(WIN32)
    # No console window, and an icon for the .exe. The .ico is rendered from gameranker.svg.
    set_target_properties(gameranker PROPERTIES WIN32_EXECUTABLE ON)
    target_sources(gameranker PRIVATE packaging/gameranker.rc)
    # Windows looks for DLLs next to the .exe, so put Qt's there to make the build runnable.
    add_custom_command(TARGET gameranker POST_BUILD
        COMMAND "$<TARGET_FILE:Qt6::windeployqt>" --verbose 0 --no-translations --no-compiler-runtime
                --skip-plugin-types position "$<TARGET_FILE:gameranker>"
        COMMENT "Copying the Qt libraries next to gameranker.exe" VERBATIM)
endif()

# The stylesheet is built into the app. Dev builds also watch the copy in the source tree and
# re-apply it on every save, so the UI can be tuned while the app runs.
qt_add_resources(gameranker "styles" PREFIX "/" FILES styles/app.qss)
qt_add_resources(gameranker "icons" PREFIX "/icons" BASE packaging FILES packaging/gameranker.svg)
option(GAMERANKER_LIVE_STYLESHEET "Load styles/app.qss from the source tree and reload it on save" ON)
if(GAMERANKER_LIVE_STYLESHEET)
    target_compile_definitions(gameranker PRIVATE
        GAMERANKER_SOURCE_STYLESHEET="${CMAKE_CURRENT_SOURCE_DIR}/styles/app.qss")
endif()

include(GNUInstallDirs)
install(TARGETS gameranker RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
if(WIN32)
    # `cmake --install build --prefix <folder>` makes a self-contained copy, with Qt included.
    qt_generate_deploy_app_script(TARGET gameranker OUTPUT_SCRIPT GAMERANKER_DEPLOY_SCRIPT NO_TRANSLATIONS
        NO_COMPILER_RUNTIME DEPLOY_TOOL_OPTIONS --skip-plugin-types position)
    install(SCRIPT ${GAMERANKER_DEPLOY_SCRIPT})
    # The Visual C++ runtime as plain DLLs, so nobody has to install it.
    set(CMAKE_INSTALL_SYSTEM_RUNTIME_DESTINATION ${CMAKE_INSTALL_BINDIR})
    include(InstallRequiredSystemLibraries)
else()
    # `cmake --install build --prefix ~/.local` puts Game Ranker in the desktop's app launcher.
    set(GAMERANKER_INSTALLED_EXE "${CMAKE_INSTALL_FULL_BINDIR}/gameranker")
    configure_file(packaging/gameranker.desktop.in gameranker.desktop @ONLY)
    install(FILES ${CMAKE_CURRENT_BINARY_DIR}/gameranker.desktop DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)
    install(FILES packaging/gameranker.svg DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/scalable/apps)
endif()

# ---- Tests ----
enable_testing()
qt_add_executable(tst_core tests/tst_core.cpp)
target_link_libraries(tst_core PRIVATE gameranker_core Qt6::Test)
add_test(NAME tst_core COMMAND tst_core)
if(WIN32)
    set_tests_properties(tst_core PROPERTIES
        ENVIRONMENT_MODIFICATION "PATH=path_list_prepend:$<TARGET_FILE_DIR:Qt6::Core>")
endif()
