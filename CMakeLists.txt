cmake_minimum_required(VERSION 3.21)
project(nihility-center VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
add_compile_options(-Wall -Wextra)

find_package(Qt6 REQUIRED COMPONENTS GuiPrivate Quick QuickControls2 Network Concurrent DBus Widgets Svg ShaderTools)
find_package(ZLIB REQUIRED)
qt_standard_project_setup(REQUIRES 6.5)

qt_add_executable(nihility-center
  src/main.cpp
  src/app.cpp src/app.h
  src/catalog.cpp src/catalog.h
  src/channels.cpp src/channels.h
  src/store.cpp src/store.h src/changelock.h src/suite.h
  src/nixlog.cpp src/nixlog.h
  src/backups.cpp src/backups.h
  src/appimages.cpp src/appimages.h
  src/flakes.cpp src/flakes.h src/forge.h
  src/trial.cpp src/trial.h src/desktop.h
  src/pictures.cpp src/pictures.h
  src/permissions.cpp src/permissions.h
  src/services.cpp src/services.h
  src/theme.cpp src/theme.h src/ansitext.cpp src/ansitext.h
  src/computer.cpp src/computer.h src/health.cpp src/health.h
  src/leftovers.cpp src/leftovers.h
  src/storage.cpp src/storage.h
  src/flakefile.cpp src/flakefile.h
  src/configtext.cpp src/configtext.h
  src/screenfile.cpp src/screenfile.h
  src/screens.cpp src/screens.h
  src/compositorfile.cpp src/compositorfile.h
  src/compositor.cpp src/compositor.h
  src/icons.cpp src/icons.h
  src/iconthemes.cpp src/iconthemes.h src/folderpaint.cpp src/folderpaint.h
  src/pointers.cpp src/pointers.h
  src/looks.cpp src/looks.h
  src/templatefile.cpp src/templatefile.h src/markdown.h
  src/templates.cpp src/templates.h
  src/nixerror.cpp src/nixerror.h
  src/report.cpp src/report.h
  src/updates.cpp src/updates.h src/news.cpp src/news.h
  src/protons.cpp src/protons.h
  src/gaming.cpp src/gaming.h src/recap.cpp src/recap.h src/crash.cpp src/crash.h
  src/defaults.cpp src/defaults.h
  src/shaders.cpp src/shaders.h
  src/keeper.cpp src/keeper.h
  src/wizard.cpp src/wizard.h
)
target_compile_definitions(nihility-center PRIVATE NIHILITY_CENTER_VERSION="${PROJECT_VERSION}" NIHILITY_CENTER_ADDRESS="${NIHILITY_CENTER_ADDRESS}")

file(GLOB QML_FILES RELATIVE ${CMAKE_CURRENT_SOURCE_DIR} qml/*.qml)
file(GLOB APP_ICONS RELATIVE ${CMAKE_CURRENT_SOURCE_DIR} data/nihility-*-app.svg)
file(GLOB LOGOS RELATIVE ${CMAKE_CURRENT_SOURCE_DIR} data/desktops/*.svg)
file(GLOB FOLDERS RELATIVE ${CMAKE_CURRENT_SOURCE_DIR} data/folders/*/*.svg)
foreach(file ${QML_FILES})
  get_filename_component(name ${file} NAME)
  set_source_files_properties(${file} PROPERTIES QT_RESOURCE_ALIAS ${name})
endforeach()

set_source_files_properties(qml/Tr.qml qml/Motion.qml qml/PresetList.qml qml/EditMenu.qml PROPERTIES QT_QML_SINGLETON_TYPE TRUE)

qt_add_qml_module(nihility-center URI NihilityCenter QML_FILES ${QML_FILES} RESOURCES data/compositor.json data/featured.json data/filetypes.json data/matches.json data/services.json data/templates.json data/iconthemes.json data/protons.json data/variables.json data/options.nix data/zephyro.svg data/nihility-center.svg ${APP_ICONS} data/acheron.png ${LOGOS} ${FOLDERS})
qt_add_shaders(nihility-center shaders PREFIX /qt/qml/NihilityCenter FILES qml/glass.frag OUTPUTS glass.frag.qsb)
target_link_libraries(nihility-center PRIVATE Qt6::GuiPrivate Qt6::Quick Qt6::QuickControls2 Qt6::Network Qt6::Concurrent Qt6::DBus Qt6::Widgets Qt6::Svg ZLIB::ZLIB)

include(GNUInstallDirs)
install(TARGETS nihility-center RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
install(FILES data/nihility-center.desktop DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)

# The rest of the family is the same program under other names, see src/suite.h.
foreach(member nihility-store nihility-customisation nihility-gaming nihility-hello)
  add_custom_command(TARGET nihility-center POST_BUILD COMMAND ${CMAKE_COMMAND} -E create_symlink nihility-center ${member})
  install(CODE "file(CREATE_LINK nihility-center \"\$ENV{DESTDIR}${CMAKE_INSTALL_FULL_BINDIR}/${member}\" SYMBOLIC)")
  install(FILES data/${member}.desktop DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)
  install(FILES data/${member}-app.svg DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/scalable/apps RENAME ${member}.svg)
endforeach()
# The launcher icon has its own tile. The app and the tray keep data/nihility-center.svg.
install(FILES data/nihility-center-app.svg DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/scalable/apps RENAME nihility-center.svg)
# For the message about the flakes.
install(FILES data/nihility-flakes.svg DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/scalable/apps)
install(FILES data/nihility-symbolic.svg DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/symbolic/apps)
install(FILES matugen/nihility-center.json DESTINATION ${CMAKE_INSTALL_DATADIR}/nihility-center/matugen)

# The checks of the logic: cmake -DBUILD_TESTING=ON, then ctest.
option(BUILD_TESTING "Build the checks" OFF)
if(BUILD_TESTING)
  enable_testing()
  find_package(Qt6 REQUIRED COMPONENTS Test)
  qt_add_executable(test-screens tests/screens.cpp src/screens.cpp src/screens.h src/configtext.cpp src/configtext.h src/screenfile.cpp src/screenfile.h)
  target_link_libraries(test-screens PRIVATE Qt6::Test Qt6::Network Qt6::Concurrent)
  add_test(NAME screens COMMAND test-screens)
  qt_add_executable(test-compositor tests/compositor.cpp src/compositorfile.cpp src/compositorfile.h src/configtext.cpp src/configtext.h)
  target_link_libraries(test-compositor PRIVATE Qt6::Test)
  add_test(NAME compositor COMMAND test-compositor)
  qt_add_executable(test-iconthemes tests/iconthemes.cpp src/iconthemes.cpp src/iconthemes.h src/folderpaint.cpp src/folderpaint.h src/configtext.cpp src/configtext.h)
  target_link_libraries(test-iconthemes PRIVATE Qt6::Test Qt6::Quick Qt6::Svg Qt6::Concurrent)
  add_test(NAME iconthemes COMMAND test-iconthemes)
  qt_add_executable(test-looks tests/looks.cpp src/looks.cpp src/looks.h src/iconthemes.cpp src/iconthemes.h src/folderpaint.cpp src/folderpaint.h src/icons.cpp src/icons.h src/configtext.cpp src/configtext.h)
  target_link_libraries(test-looks PRIVATE Qt6::Test Qt6::Quick Qt6::Svg Qt6::Concurrent)
  add_test(NAME looks COMMAND test-looks)
  qt_add_executable(test-pointers tests/pointers.cpp src/pointers.cpp src/pointers.h src/icons.cpp src/icons.h)
  target_link_libraries(test-pointers PRIVATE Qt6::Test Qt6::Quick Qt6::Concurrent ZLIB::ZLIB)
  add_test(NAME pointers COMMAND test-pointers)
  set_tests_properties(pointers PROPERTIES ENVIRONMENT QT_QPA_PLATFORM=offscreen)
  qt_add_executable(test-templates tests/templates.cpp src/templates.cpp src/templates.h src/templatefile.cpp src/templatefile.h src/configtext.cpp src/configtext.h)
  target_link_libraries(test-templates PRIVATE Qt6::Test Qt6::Network Qt6::Concurrent)
  add_test(NAME templates COMMAND test-templates)
  qt_add_executable(test-lock tests/lock.cpp src/store.cpp src/store.h src/channels.cpp src/channels.h src/services.cpp src/services.h src/nixlog.cpp src/nixlog.h src/catalog.cpp src/catalog.h src/trial.cpp src/trial.h)
  target_link_libraries(test-lock PRIVATE Qt6::Test Qt6::Gui Qt6::Network Qt6::Concurrent ZLIB::ZLIB)
  add_test(NAME lock COMMAND test-lock)
  qt_add_executable(test-services tests/services.cpp src/store.cpp src/store.h src/channels.cpp src/channels.h src/services.cpp src/services.h src/nixlog.cpp src/nixlog.h src/catalog.cpp src/catalog.h src/trial.cpp src/trial.h)
  qt_add_resources(test-services catalogue PREFIX /qt/qml/NihilityCenter FILES data/services.json)
  target_compile_definitions(test-services PRIVATE SOURCE="${CMAKE_SOURCE_DIR}")
  target_link_libraries(test-services PRIVATE Qt6::Test Qt6::Gui Qt6::Network Qt6::Concurrent ZLIB::ZLIB)
  add_test(NAME services COMMAND test-services)
  qt_add_executable(test-catalog tests/catalog.cpp src/channels.cpp src/channels.h src/catalog.cpp src/catalog.h)
  qt_add_resources(test-catalog lists PREFIX /qt/qml/NihilityCenter FILES data/matches.json data/featured.json)
  target_link_libraries(test-catalog PRIVATE Qt6::Test Qt6::Gui Qt6::Network Qt6::Concurrent ZLIB::ZLIB)
  add_test(NAME catalog COMMAND test-catalog)
  qt_add_executable(test-theme tests/theme.cpp src/theme.cpp src/theme.h src/ansitext.cpp src/ansitext.h)
  target_link_libraries(test-theme PRIVATE Qt6::Gui Qt6::Test)
  add_test(NAME theme COMMAND test-theme)
  set_tests_properties(theme PROPERTIES ENVIRONMENT QT_QPA_PLATFORM=offscreen)
  qt_add_executable(test-nixerror tests/nixerror.cpp src/nixerror.cpp src/nixerror.h)
  target_link_libraries(test-nixerror PRIVATE Qt6::Test)
  add_test(NAME nixerror COMMAND test-nixerror)
  qt_add_executable(test-ansitext tests/ansitext.cpp src/ansitext.cpp src/ansitext.h)
  target_link_libraries(test-ansitext PRIVATE Qt6::Test Qt6::Gui)
  add_test(NAME ansitext COMMAND test-ansitext)
  qt_add_executable(test-health tests/health.cpp src/health.cpp src/health.h)
  target_link_libraries(test-health PRIVATE Qt6::Test Qt6::DBus Qt6::Concurrent)
  add_test(NAME health COMMAND test-health)
  qt_add_executable(test-gaming tests/gaming.cpp src/protons.cpp src/protons.h src/gaming.cpp src/gaming.h src/shaders.cpp src/shaders.h src/configtext.cpp src/configtext.h)
  target_link_libraries(test-gaming PRIVATE Qt6::Test Qt6::Gui Qt6::Network)
  add_test(NAME gaming COMMAND test-gaming)
  qt_add_executable(test-crash tests/crash.cpp src/crash.cpp src/crash.h src/nixerror.cpp src/nixerror.h src/protons.cpp src/protons.h src/shaders.cpp src/shaders.h src/configtext.cpp src/configtext.h)
  target_link_libraries(test-crash PRIVATE Qt6::Test Qt6::Gui Qt6::Network Qt6::Concurrent)
  add_test(NAME crash COMMAND test-crash)
  qt_add_executable(test-recap tests/recap.cpp src/recap.cpp src/recap.h src/protons.cpp src/protons.h src/gaming.cpp src/gaming.h src/shaders.cpp src/shaders.h src/configtext.cpp src/configtext.h)
  target_link_libraries(test-recap PRIVATE Qt6::Test Qt6::Gui Qt6::Network)
  add_test(NAME recap COMMAND test-recap)
  qt_add_executable(test-flakefile tests/flakefile.cpp src/flakefile.cpp src/flakefile.h)
  target_link_libraries(test-flakefile PRIVATE Qt6::Test)
  add_test(NAME flakefile COMMAND test-flakefile)
  qt_add_executable(test-leftovers tests/leftovers.cpp src/leftovers.cpp src/leftovers.h src/appimages.cpp src/appimages.h src/store.cpp src/store.h src/channels.cpp src/channels.h src/services.cpp src/services.h src/nixlog.cpp src/nixlog.h src/catalog.cpp src/catalog.h src/trial.cpp src/trial.h)
  target_link_libraries(test-leftovers PRIVATE Qt6::Test Qt6::Gui Qt6::Network Qt6::Concurrent ZLIB::ZLIB)
  add_test(NAME leftovers COMMAND test-leftovers)
  qt_add_executable(test-appimages tests/appimages.cpp src/appimages.cpp src/appimages.h src/store.cpp src/store.h src/channels.cpp src/channels.h src/services.cpp src/services.h src/nixlog.cpp src/nixlog.h src/catalog.cpp src/catalog.h src/trial.cpp src/trial.h)
  target_link_libraries(test-appimages PRIVATE Qt6::Test Qt6::Gui Qt6::Network Qt6::Concurrent ZLIB::ZLIB)
  add_test(NAME appimages COMMAND test-appimages)
  find_program(RSYNC rsync)
  if(RSYNC)
    add_test(NAME backup COMMAND bash ${CMAKE_SOURCE_DIR}/tests/backup.sh)
  endif()
  qt_add_executable(test-updates tests/updates.cpp src/updates.cpp src/updates.h src/configtext.cpp src/configtext.h)
  target_link_libraries(test-updates PRIVATE Qt6::Test)
  add_test(NAME updates COMMAND test-updates)
  qt_add_executable(test-defaults tests/defaults.cpp src/defaults.cpp src/defaults.h src/desktop.h src/configtext.cpp src/configtext.h)
  qt_add_resources(test-defaults groups PREFIX /qt/qml/NihilityCenter FILES data/filetypes.json)
  target_link_libraries(test-defaults PRIVATE Qt6::Test)
  add_test(NAME defaults COMMAND test-defaults)
  # Needs a folder on btrfs or XFS: KEEP_FILES_TEST=/folder ctest. Without one, it is skipped.
  qt_add_executable(test-keeper tests/keeper.cpp src/keeper.cpp src/keeper.h src/changelock.h)
  target_link_libraries(test-keeper PRIVATE Qt6::Test Qt6::Gui Qt6::Concurrent)
  add_test(NAME keeper COMMAND test-keeper)
endif()
