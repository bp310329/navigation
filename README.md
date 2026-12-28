Software of navigation device based on Raspberry Pi 4. Developing a C++ application using Qt Quick/QML, integrating MapLibre Native Qt for map rendering and Valhalla for route calculation based on OpenStreetMap data. 
The project also involves working with Linux, CMake, native ARM64 library compilation, and hardware-software integration. Ultimately this projects will consists of this device and mobile app to create routes. [WIP]

## Building

Requires Qt 6.8+ (Quick, Location, Positioning, Network), MapLibre Native Qt and Ninja.

Each device keeps its own paths in `CMakeUserPresets.json`, which is not committed:

1. Copy `CMakeUserPresets.json.example` to `CMakeUserPresets.json`.
2. Set `inherits` to `windows` or `linux`.
3. Set `CMAKE_PREFIX_PATH` to this device's Qt and MapLibre install directories.
4. Set `NAV_VALHALLA_URL` to this device's Valhalla server.
5. Set `NAV_MAP_STYLE` to the map style: the online OpenFreeMap URL, or the local style of the offline map (see below).

Then run:

```sh
cmake --preset local
cmake --build --preset local
```

The output goes to `build/local/`. In VS Code, CMake Tools picks up the `local` preset automatically.
To use a different Valhalla server without rebuilding, set the `NAV_VALHALLA_URL` environment variable (and `NAV_MAP_STYLE` for the map) before starting the app.

### Offline map

The map can be shown without internet from local vector tiles, built from the same OSM extract as the Valhalla routing data:

```sh
scripts/build-offline-map.sh ~/dev/data/poland-261103.osm.pbf ~/dev/map-data
```

This downloads its own Java runtime and Planetiler, then builds `map.mbtiles` (OpenMapTiles schema, the same as OpenFreeMap) and a style with its fonts and icons, all in `~/dev/map-data`. The first run also downloads ~1 GB of coastline and Natural Earth data. For all of Poland it takes a few hours on a Raspberry Pi 4.

Building the tiles on a PC is much faster. Planetiler there works the same way (Java 25, `--output=…/poland.mbtiles`); any OpenMapTiles-schema `.mbtiles` fits. Copy it to the device and link it into place, then prepare only the style:

```sh
ln -s ~/mapdata/pi-maps/poland.mbtiles ~/dev/map-data/map.mbtiles
scripts/build-offline-map.sh --style-only ~/dev/map-data
```

Then set `NAV_MAP_STYLE` to `~/dev/map-data/style/bright.json` (as an absolute path) in `CMakeUserPresets.json` and reconfigure. Outside the extract's area the map is empty.

## Compass

The direction of travel comes from a tilt-compensated compass: a GY-271 board (QMC5883P magnetometer, I2C address `0x2C`) and an ADXL345 accelerometer (`0x53`) on I2C bus 1, mounted together and roughly level. While navigating, the map is turned so the direction of travel points up; otherwise north stays up and only the position arrow turns. Above about 15 km/h the GPS course is used; the compass covers slow driving and stops. Without the sensors, or when simulating, the GPS course is used while moving.

- **Calibration:** in Settings, tap **Calibrate** next to Compass and slowly turn the device in all directions (flat, tilted, on its edges, upside down) until the bar is full. This removes the field of nearby electronics and finds how the magnetometer chip is turned relative to the accelerometer. Repeat it when the electronics around the sensors change. It is stored in `~/.config/navigation/navigation.conf`.
- **Alignment while driving:** above 18 km/h on straight roads, the GPS course corrects the compass. It learns the magnetic declination, how the boards are turned in the vehicle and the vehicle's own magnetic field, and keeps them for the next start. After about 30 such GPS fixes (a few minutes of driving in different directions) the compass is aligned.
- **Magnetic disturbance:** steel, a speaker or a magnet close to the sensors bends the field, and the heading from it can then be far off. When the measured field's strength or angle to the horizon doesn't match the calibration's, the compass is not used (Settings shows "Magnetic disturbance nearby") until it is back to normal for 2 seconds.



### Bluetooth connection

The phone connects to this device; the device never searches for or connects to the phone.

- The device offers a Bluetooth Classic (RFCOMM) service under the Serial Port Profile UUID `00001101-0000-1000-8000-00805F9B34FB`, named "Navigation", while the app runs. The phone app connects to it. One phone can be connected at a time.
- Pair the phone with the device in the system Bluetooth settings first.
- Tap the Bluetooth status in the top-left corner to see the connected phone and to disconnect it.
- Messages in both directions are UTF-8 JSON, one per line, each ending with `\n`.
- The device answers each message with an acknowledgement: `{"type":"ack","ok":true}`, or `{"type":"ack","ok":false,"error":"<reason>"}` if it can't use the route, e.g. `"unsupported vehicle"` or `"too many stops (at most 19)"`.

### Route format

```json
{
    "type": "route",
    "version": 1,
    "vehicle": "motorcycle",
    "scenicRoads": true,
    "start": { "lat": 52.2297, "lon": 21.0122 },
    "pois": [
        { "order": 1, "id": "node/123", "name": "Castle", "category": "historic=castle", "lat": 52.1, "lon": 21.2 }
    ]
}
```

- `pois` are the stops, visited by ascending `order` (whole numbers, each used once). A route can have at most 18 stops. `name`, `id` and `category` are optional.
- `vehicle` is `"car"`, `"motorcycle"` or `"bike"` (`"bicycle"` is accepted too). `scenicRoads: true` prefers quieter roads even when that takes longer. Both are optional (car, no scenic roads).
- The route starts at the device's current position and, after the last stop, returns to `start`. Without `start` it returns to where the route was calculated.

The route is requested from Valhalla the same way the phone app requests it, so with the same map data both get the same route:

| `vehicle` | Valhalla costing | Options with `scenicRoads: true` |
|---|---|---|
| `car` | `auto` | `use_highways: 0.3`, `use_tolls: 0.5` |
| `motorcycle` | `motorcycle` | `use_highways: 0.2`, `use_tolls: 0.5`, `use_trails: 0.0` |
| `bike` | `bicycle` | `bicycle_type: "Hybrid"`, `use_roads: 0.3`, `use_hills: 0.5` |

Without scenic roads no options are sent, and Valhalla's defaults apply. Every location is a `break`, without a heading. The phone app's server (Stadia Maps) can run another Valhalla version or newer map data than this device, so routes can still differ slightly.

The vehicle and scenic roads choice apply only to that route, including when it is recalculated after leaving it. Routes created on the device by tapping the map always use the defaults.

`TripReceiver::receive()` takes this data and calculates the route from the current position, through the stops and back to the start. While navigating, stops are reached in order. If the car leaves the route, the new route goes only through the stops that haven't been reached yet.

To test without a phone, load a route from a file:

```sh
appnavigation --trip testdata/trip-katowice.json
```
