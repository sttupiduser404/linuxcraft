cmake_minimum_required(VERSION 3.21)
project(linuxcraft VERSION 0.2.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_AUTOMOC ON)
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release CACHE STRING "" FORCE)
endif()

# Полная версия с меткой пре-релиза. При выпуске её задаёт тег: v0.1.0-alpha → 0.1.0-alpha
set(LINUXCRAFT_VERSION "${PROJECT_VERSION}-alpha" CACHE STRING "Версия программы")
option(LINUXCRAFT_WEBVIEW "Встроенное окно входа (Qt WebEngine)" ON)
set(LINUXCRAFT_CONTACT "https://github.com/sttupiduser404/linuxcraft" CACHE STRING
    "Ссылка на репозиторий: уходит в User-Agent, этого требует PaperMC")
option(LINUXCRAFT_TESTS "Собрать тесты" ON)
option(LINUXCRAFT_ONLINE_TEST "Проверка настоящих сервисов, нужен интернет" OFF)

find_package(Qt6 6.2 REQUIRED COMPONENTS Core Gui Widgets Network)

add_library(linuxcraft_core STATIC
  src/core/Http.cpp src/core/Http.h
  src/core/Endpoints.h
  src/core/Properties.cpp src/core/Properties.h
  src/core/ServerStore.cpp src/core/ServerStore.h
  src/core/VersionCatalog.cpp src/core/VersionCatalog.h
  src/core/JavaRuntime.cpp src/core/JavaRuntime.h
  src/core/Addons.cpp src/core/Addons.h
  src/core/LanBeacon.cpp src/core/LanBeacon.h
  src/core/Players.cpp src/core/Players.h
  src/core/Installer.cpp src/core/Installer.h
  src/core/ServerProcess.cpp src/core/ServerProcess.h
  src/core/Playit.cpp src/core/Playit.h)
target_include_directories(linuxcraft_core PUBLIC src)
target_link_libraries(linuxcraft_core PUBLIC Qt6::Core Qt6::Network)
target_compile_definitions(linuxcraft_core PUBLIC LINUXCRAFT_VERSION="${LINUXCRAFT_VERSION}"
                                                 LINUXCRAFT_CONTACT="${LINUXCRAFT_CONTACT}")
target_compile_options(linuxcraft_core PUBLIC -Wall -Wextra)

add_library(linuxcraft_ui STATIC
  src/ui/MainWindow.cpp src/ui/MainWindow.h
  src/ui/ServerPage.cpp src/ui/ServerPage.h
  src/ui/SettingsPage.cpp src/ui/SettingsPage.h
  src/ui/AddonsPage.cpp src/ui/AddonsPage.h
  src/ui/PlayersPage.cpp src/ui/PlayersPage.h
  src/ui/VersionDialog.cpp src/ui/VersionDialog.h
  src/ui/Language.cpp src/ui/Language.h
  src/ui/SharePage.cpp src/ui/SharePage.h
  src/ui/CreateDialog.cpp src/ui/CreateDialog.h
  src/ui/LoginWindow.cpp src/ui/LoginWindow.h
  src/ui/Theme.cpp src/ui/Theme.h)
target_link_libraries(linuxcraft_ui PUBLIC linuxcraft_core Qt6::Gui Qt6::Widgets)

if(LINUXCRAFT_WEBVIEW)
  find_package(Qt6 COMPONENTS WebEngineWidgets QUIET)
  if(Qt6WebEngineWidgets_FOUND)
    target_link_libraries(linuxcraft_ui PUBLIC Qt6::WebEngineWidgets)
    target_compile_definitions(linuxcraft_ui PUBLIC LINUXCRAFT_WEBVIEW)
    message(STATUS "Вход: встроенное окно (Qt WebEngine)")
  else()
    message(WARNING "Qt WebEngine не найден: вход будет открываться в обычном браузере")
  endif()
endif()

qt_add_resources(linuxcraft_ui icons PREFIX "/" BASE packaging/icons FILES
  packaging/icons/16x16/linuxcraft.png packaging/icons/32x32/linuxcraft.png
  packaging/icons/48x48/linuxcraft.png packaging/icons/128x128/linuxcraft.png
  packaging/icons/256x256/linuxcraft.png)

qt_add_resources(linuxcraft_ui widgets PREFIX "/ui" BASE packaging/ui FILES
  packaging/ui/check.png packaging/ui/check@2x.png packaging/ui/dash.png packaging/ui/dash@2x.png
  packaging/ui/up.png packaging/ui/up@2x.png packaging/ui/down.png packaging/ui/down@2x.png)

qt_add_resources(linuxcraft_ui translations PREFIX "/i18n" BASE i18n FILES i18n/en.json)

add_executable(linuxcraft src/main.cpp)
target_link_libraries(linuxcraft PRIVATE linuxcraft_ui)

include(GNUInstallDirs)
install(TARGETS linuxcraft RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
install(FILES packaging/linuxcraft.desktop DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)
foreach(size 16 24 32 48 64 128 256 512)
  install(FILES packaging/icons/${size}x${size}/linuxcraft.png
          DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/${size}x${size}/apps)
endforeach()

# Пакет .deb: cpack -G DEB
string(REPLACE "-" "~" LINUXCRAFT_DEB_VERSION "${LINUXCRAFT_VERSION}") # ~alpha считается старше релиза
set(CPACK_GENERATOR DEB)
set(CPACK_PACKAGE_NAME linuxcraft)
set(CPACK_PACKAGE_VERSION "${LINUXCRAFT_DEB_VERSION}")
set(CPACK_PACKAGE_CONTACT "LinuxCraft <noreply@linuxcraft.invalid>")
set(CPACK_PACKAGE_DESCRIPTION_SUMMARY "Run a Minecraft server and share it with friends")
set(CPACK_PACKAGE_DESCRIPTION "Downloads the server and Java, edits server.properties\nand gives friends an address through playit.gg.")
set(CPACK_PACKAGE_HOMEPAGE_URL "${LINUXCRAFT_CONTACT}")
set(CPACK_PACKAGING_INSTALL_PREFIX /usr)
set(CPACK_STRIP_FILES ON)
set(CPACK_DEBIAN_PACKAGE_SECTION games)
set(CPACK_DEBIAN_PACKAGE_SHLIBDEPS ON)
set(CPACK_DEBIAN_PACKAGE_DEPENDS "qt6-qpa-plugins, tar, ca-certificates")
set(CPACK_DEBIAN_PACKAGE_RECOMMENDS "qt6-wayland, qt6-translations-l10n, xdg-utils")
set(CPACK_DEBIAN_FILE_NAME "linuxcraft_${LINUXCRAFT_VERSION}_amd64.deb")
if(CMAKE_SYSTEM_PROCESSOR MATCHES "aarch64")
  set(CPACK_DEBIAN_FILE_NAME "linuxcraft_${LINUXCRAFT_VERSION}_arm64.deb")
endif()
include(CPack)

if(LINUXCRAFT_TESTS)
  find_package(Qt6 COMPONENTS Test QUIET)
  if(Qt6Test_FOUND)
    enable_testing()
    foreach(t core ui)
      add_executable(test_${t} tests/test_${t}.cpp tests/MockHttp.h)
      target_link_libraries(test_${t} PRIVATE linuxcraft_ui Qt6::Test)
      target_compile_definitions(test_${t} PRIVATE TEST_DIR="${CMAKE_CURRENT_SOURCE_DIR}/tests")
      add_test(NAME ${t} COMMAND test_${t})
      set_tests_properties(${t} PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QTWEBENGINE_DISABLE_SANDBOX=1")
    endforeach()
    find_package(Python3 COMPONENTS Interpreter QUIET)
    if(Python3_FOUND)
      add_test(NAME translations COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/i18n/strings.py --check)
    endif()
    if(LINUXCRAFT_ONLINE_TEST)
      add_executable(test_online tests/test_online.cpp)
      target_link_libraries(test_online PRIVATE linuxcraft_core Qt6::Test)
    endif()
  endif()
endif()
