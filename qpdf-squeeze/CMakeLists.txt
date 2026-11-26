# SPDX-License-Identifier: Apache-2.0
# Copyright (c) 2026 QPDF Squeeze Contributors
# Based on qpdf (https://github.com/qpdf/qpdf)

cmake_policy(SET CMP0100 NEW)

find_package(JPEG REQUIRED)

add_library(qpdf-squeeze-core STATIC
  PdfCompressor.hh
  PdfCompressor.cc
)

target_include_directories(qpdf-squeeze-core
  PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}
  PRIVATE
    ${JPEG_INCLUDE}
)

target_link_libraries(qpdf-squeeze-core
  PUBLIC
    libqpdf
  PRIVATE
    JPEG::JPEG
)

# Unit test for the compression engine (no Qt/display required)
add_executable(qpdf-squeeze-test
  test_compressor.cc
)
target_link_libraries(qpdf-squeeze-test
  PRIVATE
    qpdf-squeeze-core
    libqpdf
)
add_test(
  NAME qpdf-squeeze-compressor
  COMMAND qpdf-squeeze-test
)

# Qt6 Desktop GUI
find_package(Qt6 COMPONENTS Widgets Network REQUIRED)

set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)

set(QPDF_SQUEEZE_SOURCES
  main.cc
  LaunchRequest.hh
  PlatformOpen.hh
  SingleInstanceIpc.hh
  SingleInstanceIpc.cc
  ContextMenuInstaller.hh
  ContextMenuInstaller.cc
  MainWindow.hh
  MainWindow.cc
  QuickCompressDialog.hh
  QuickCompressDialog.cc
  DropFileTable.hh
  DropFileTable.cc
  CompressionWorker.hh
  CompressionWorker.cc
  AboutDialog.hh
  AboutDialog.cc
  resources.qrc
)

if(WIN32)
  list(APPEND QPDF_SQUEEZE_SOURCES qpdf-squeeze.rc)
endif()

add_executable(qpdf-squeeze WIN32
  ${QPDF_SQUEEZE_SOURCES}
)

target_link_libraries(qpdf-squeeze
  PRIVATE
    qpdf-squeeze-core
    Qt6::Widgets
    Qt6::Network
)

if(WIN32)
  target_link_libraries(qpdf-squeeze PRIVATE Advapi32)
endif()

# Qt MOC/RCC-generated code may use C-style casts; relax only that warning for the GUI target.
if(NOT MSVC)
  target_compile_options(qpdf-squeeze PRIVATE -Wno-old-style-cast)
endif()

add_executable(qpdf-squeeze-gui-test
  test_gui.cc
  LaunchRequest.hh
  PlatformOpen.hh
  SingleInstanceIpc.hh
  SingleInstanceIpc.cc
  QuickCompressDialog.hh
  QuickCompressDialog.cc
  CompressionWorker.hh
  CompressionWorker.cc
  resources.qrc
)
target_link_libraries(qpdf-squeeze-gui-test
  PRIVATE
    qpdf-squeeze-core
    Qt6::Widgets
    Qt6::Network
)
if(NOT MSVC)
  target_compile_options(qpdf-squeeze-gui-test PRIVATE -Wno-old-style-cast)
endif()
add_test(
  NAME qpdf-squeeze-quick-gui
  COMMAND qpdf-squeeze-gui-test
)

install(TARGETS qpdf-squeeze
  RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
  COMPONENT ${COMPONENT_CLI}
)

if(UNIX AND NOT APPLE)
  install(FILES assets/qpdf-squeeze.png
    DESTINATION ${CMAKE_INSTALL_DATAROOTDIR}/icons/hicolor/256x256/apps
    COMPONENT ${COMPONENT_CLI}
  )
  install(FILES assets/qpdf-squeeze.desktop
    DESTINATION ${CMAKE_INSTALL_DATAROOTDIR}/applications
    COMPONENT ${COMPONENT_CLI}
  )
endif()
