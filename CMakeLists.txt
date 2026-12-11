# cgCalc for Linux (X11, Cairo + Pango). Windows builds with cgCalc.sln, Android with android/.
#   cmake -S . -B build/linux -DCMAKE_BUILD_TYPE=Release
#   cmake --build build/linux -j
cmake_minimum_required(VERSION 3.16)
project(cgCalc CXX)

if(NOT UNIX OR APPLE OR ANDROID)
  message(FATAL_ERROR "This CMake build is for Linux; Windows uses cgCalc.sln, Android android/")
endif()

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()

find_package(PkgConfig REQUIRED)
pkg_check_modules(GUI REQUIRED IMPORTED_TARGET x11 xext cairo cairo-xlib pangocairo)

add_executable(cgCalc
  src/Calc.cpp
  src/Settings.cpp
  src/model/UiModel.cpp
  src/model/UiCommands.cpp
  src/model/UiDisplay.cpp
  src/desktop/DesktopView.cpp
  src/linux/main.cpp
  src/linux/CairoPainter.cpp
  src/linux/X11Popup.cpp
  src/linux/SettingsWindow.cpp
  src/linux/SettingsStore.cpp)
target_include_directories(cgCalc PRIVATE src)
target_compile_options(cgCalc PRIVATE -Wall -Wextra -Wno-unused-parameter)
target_link_libraries(cgCalc PRIVATE PkgConfig::GUI)

# Install: the program, its menu entry and its icons (hicolor theme)
#   cmake --install build/linux --prefix ~/.local     (or /usr/local with sudo)
include(GNUInstallDirs)
install(TARGETS cgCalc RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
install(FILES src/linux/cgcalc.desktop DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)
foreach(size 16 24 32 48 64 128 256)
  install(FILES src/linux/icons/cgcalc-${size}.png DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/${size}x${size}/apps
          RENAME cgcalc.png)
endforeach()

# Packages (.deb, and .rpm when rpmbuild is there): cpack --config build/linux/CPackConfig.cmake
# tools/linux/package.sh builds them on an old distribution in a container, so they install on newer ones too.
file(READ src/version.h _ver)
string(REGEX MATCH "CGCALC_VERSION_MAJOR +([0-9]+)" _ "${_ver}")
set(_major ${CMAKE_MATCH_1})
string(REGEX MATCH "CGCALC_VERSION_MINOR +([0-9]+)" _ "${_ver}")
set(CPACK_PACKAGE_NAME cgcalc)
set(CPACK_PACKAGE_VERSION ${_major}.${CMAKE_MATCH_1})
set(CPACK_PACKAGE_CONTACT "Keijo 'Kegetys' Ruotsalainen")
set(CPACK_PACKAGE_VENDOR "Keijo 'Kegetys' Ruotsalainen")
set(CPACK_PACKAGE_DESCRIPTION_SUMMARY "RPN calculator for graphics programmers")
set(CPACK_PACKAGE_DESCRIPTION "A small, fast-starting RPN calculator for 3D graphics programmers: vectors (vec2/3/4, dot, cross, ...), IEEE float emulation (f8 E4M3, f16, bf16, f32, f64) and int / hex / bin views of 64-bit integers or of float bits.")
set(CPACK_PACKAGING_INSTALL_PREFIX /usr)
set(CPACK_STRIP_FILES ON)
set(CPACK_GENERATOR DEB)

# .deb: dependencies found from the libraries the program uses (dpkg-shlibdeps)
set(CPACK_DEBIAN_FILE_NAME DEB-DEFAULT)
set(CPACK_DEBIAN_PACKAGE_SECTION math)
set(CPACK_DEBIAN_PACKAGE_SHLIBDEPS ON)

# .rpm: dependencies found automatically; the shared folders belong to the system's own packages
find_program(RPMBUILD rpmbuild)
if(RPMBUILD)
  list(APPEND CPACK_GENERATOR RPM)
endif()
set(CPACK_RPM_FILE_NAME RPM-DEFAULT)
set(CPACK_RPM_PACKAGE_GROUP "Applications/Engineering")
set(_shared /usr/share/applications /usr/share/icons /usr/share/icons/hicolor)
foreach(size 16 24 32 48 64 128 256)
  list(APPEND _shared /usr/share/icons/hicolor/${size}x${size} /usr/share/icons/hicolor/${size}x${size}/apps)
endforeach()
set(CPACK_RPM_EXCLUDE_FROM_AUTO_FILELIST_ADDITION ${_shared})
include(CPack)
