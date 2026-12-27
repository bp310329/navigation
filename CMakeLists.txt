
cmake_minimum_required(VERSION 3.22)

project(navigation VERSION 0.1 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Qt
find_package(Qt6 6.8 REQUIRED COMPONENTS
    Quick
    Location
    Positioning
    Network
    Bluetooth
    SerialPort
)

# MapLibre Native for Qt
find_package(QMapLibre REQUIRED COMPONENTS Location)

qt_standard_project_setup(REQUIRES 6.8)

qt_add_executable(appnavigation
    src/main.cpp
    src/controller/NavigationController.cpp
    src/controller/TripReceiver.cpp
    src/bluetooth/BluetoothManager.cpp
    src/data/TripParser.cpp
    src/location/LocationProvider.cpp
    src/location/DummyPositionSource.cpp
    src/location/KeyboardDriver.cpp
    src/location/SerialGpsSource.cpp
    src/navigation/RouteTracker.cpp
    src/routing/RoutingService.cpp
    src/location/HeadingProvider.cpp
    src/power/BatteryMonitor.cpp
    src/power/Mcp3208.cpp
    src/sensors/CompassCalibration.cpp
    src/sensors/CompassSensor.cpp
    src/sensors/I2cDevice.cpp
    src/system/SystemController.cpp

    include/bluetooth/BluetoothManager.h
    include/controller/NavigationController.h
    include/controller/TripReceiver.h
    include/data/Destination.h
    include/data/TripParser.h
    include/data/Position.h
    include/location/LocationProvider.h
    include/location/DummyPositionSource.h
    include/location/KeyboardDriver.h
    include/location/SerialGpsSource.h
    include/navigation/RouteTracker.h
    include/routing/Route.h
    include/routing/RoutingService.h
    include/location/HeadingProvider.h
    include/power/BatteryMonitor.h
    include/power/Mcp3208.h
    include/sensors/CompassCalibration.h
    include/sensors/CompassSensor.h
    include/sensors/I2cDevice.h
    include/system/SystemController.h
)

set_source_files_properties(ui/Theme.qml ui/Icons.qml ui/Format.qml
    PROPERTIES QT_QML_SINGLETON_TYPE TRUE
)

qt_add_qml_module(appnavigation
    URI navigation
    VERSION 1.0
    DEPENDENCIES
        QtPositioning
    QML_FILES
        ui/Main.qml
        ui/Theme.qml
        ui/Icons.qml
        ui/Format.qml
        ui/components/BatteryIndicator.qml
        ui/components/BluetoothDialog.qml
        ui/components/Card.qml
        ui/components/FloatingButton.qml
        ui/components/GpsBanner.qml
        ui/components/Icon.qml
        ui/components/ManeuverBanner.qml
        ui/components/MapView.qml
        ui/components/PillButton.qml
        ui/components/RoutePanel.qml
        ui/components/SettingsDialog.qml
        ui/components/StatusBar.qml
        ui/components/TripSummary.qml
    RESOURCES
        assets/mapExample.png
)

set_target_properties(appnavigation PROPERTIES
    MACOSX_BUNDLE_BUNDLE_VERSION ${PROJECT_VERSION}
    MACOSX_BUNDLE_SHORT_VERSION_STRING
        ${PROJECT_VERSION_MAJOR}.${PROJECT_VERSION_MINOR}
    MACOSX_BUNDLE TRUE
    WIN32_EXECUTABLE TRUE
)

target_link_libraries(appnavigation
    PRIVATE
        Qt6::Quick
        Qt6::Location
        Qt6::Positioning
        Qt6::Network
        Qt6::Bluetooth
        Qt6::SerialPort
        QMapLibre::Location
)

# Configure MapLibre QML plugins for the application
qmaplibre_location_setup_plugins(appnavigation)

if(WIN32)
    # A debug Qt app refuses to load release plugins ("Cannot mix debug and
    # release libraries"), so the "maplibre" geoservices provider would be missing.
    get_target_property(_maplibreConfigs QMapLibre::PluginGeoServices IMPORTED_CONFIGURATIONS)
    if(CMAKE_BUILD_TYPE STREQUAL "Debug" AND NOT "DEBUG" IN_LIST _maplibreConfigs)
        message(WARNING
            "QMapLibre was built without a Debug configuration. "
            "The map will not render in a Debug build; use Release or RelWithDebInfo.")
    endif()

    # Copy the MapLibre DLLs next to the executable, where Windows looks for them.
    add_custom_command(TARGET appnavigation POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            $<TARGET_FILE:QMapLibre::Core>
            $<TARGET_FILE:QMapLibre::Location>
            $<TARGET_FILE:QMapLibre::QuickPrivate>
            $<TARGET_FILE_DIR:appnavigation>
    )
endif()

# Copy the geoservices plugin next to the executable, where Qt looks for it at
# runtime. A QMapLibre installed outside Qt's plugin directory (e.g. a custom
# prefix on Linux) is otherwise not found and the map stays empty.
add_custom_command(TARGET appnavigation POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E make_directory
        $<TARGET_FILE_DIR:appnavigation>/geoservices
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        $<TARGET_FILE:QMapLibre::PluginGeoServices>
        $<TARGET_FILE_DIR:appnavigation>/geoservices
)

if(UNIX AND NOT APPLE)
    # The plugin and the QMapLibre libraries carry no RPATH of their own, so
    # libQMapLibreLocation.so is not found when Qt dlopen()s the plugin. Emit
    # DT_RPATH instead of DT_RUNPATH: it also applies to libraries loaded
    # later and to their dependencies, not only to the executable's own.
    target_link_options(appnavigation PRIVATE "LINKER:--disable-new-dtags")
endif()

target_include_directories(appnavigation PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/include"
    # Generated QML type registration includes QML_ELEMENT headers by file name
    "${CMAKE_CURRENT_SOURCE_DIR}/include/bluetooth"
    "${CMAKE_CURRENT_SOURCE_DIR}/include/controller"
    "${CMAKE_CURRENT_SOURCE_DIR}/include/data"
    "${CMAKE_CURRENT_SOURCE_DIR}/include/location"
    "${CMAKE_CURRENT_SOURCE_DIR}/include/power"
    "${CMAKE_CURRENT_SOURCE_DIR}/include/routing"
    "${CMAKE_CURRENT_SOURCE_DIR}/include/sensors"
    "${CMAKE_CURRENT_SOURCE_DIR}/include/system"
)

# Default Valhalla server, set per device in CMakeUserPresets.json.
# The NAV_VALHALLA_URL environment variable overrides it at runtime.
set(NAV_VALHALLA_URL "http://localhost:8002" CACHE STRING "Default Valhalla routing server URL")
# Default map style, set per device in CMakeUserPresets.json: a URL, or the
# path of a local style (see scripts/build-offline-map.sh).
# The NAV_MAP_STYLE environment variable overrides it at runtime.
set(NAV_MAP_STYLE "https://tiles.openfreemap.org/styles/bright" CACHE STRING "Default map style URL or file path")
target_compile_definitions(appnavigation PRIVATE
    NAV_DEFAULT_VALHALLA_URL="${NAV_VALHALLA_URL}"
    NAV_DEFAULT_MAP_STYLE="${NAV_MAP_STYLE}"
)

include(GNUInstallDirs)

install(TARGETS appnavigation
    BUNDLE DESTINATION .
    LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
)
