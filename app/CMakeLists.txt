set(QML
    main.qml
    format.js
    Ambient.qml
    Big.qml
    ControlsPage.qml
    DataPages.qml
    Field.qml
    HistoryPage.qml
    HomePage.qml
    MapLayer.qml
    PromptPage.qml
    RidePage.qml
    RideDetailPage.qml
    RoundButton.qml
    ScreensPage.qml
    SettingItem.qml
    SettingsPage.qml
    TrackPage.qml
    ValuePage.qml
    ZoneBars.qml
)

if (STANDALONE)
    find_package(Qt6 REQUIRED COMPONENTS Qml Quick DBus Network)
    set(CMAKE_AUTOMOC ON)
    add_subdirectory(src)
    return()
endif()

find_package(ECM REQUIRED NO_MODULE)
find_package(AsteroidApp6 REQUIRED)
find_package(Qt6 REQUIRED COMPONENTS DBus Network)
set(CMAKE_MODULE_PATH ${ECM_MODULE_PATH} ${ASTEROID_MODULE_PATH})
include(Asteroid6CMakeSettings)
include(Asteroid6Translations)

add_subdirectory(src)

configure_file(asteroid-ride.in ${CMAKE_CURRENT_BINARY_DIR}/asteroid-ride @ONLY)
install(PROGRAMS ${CMAKE_CURRENT_BINARY_DIR}/asteroid-ride DESTINATION ${CMAKE_INSTALL_BINDIR})

build_translations(i18n)
generate_desktop(${CMAKE_CURRENT_SOURCE_DIR} asteroid-ride)
