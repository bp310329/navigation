pragma Singleton
import QtQuick

// Distances and durations as shown in the UI
QtObject {
    function duration(seconds) {
        const minutes = Math.max(1, Math.round(seconds / 60))
        if (minutes < 60)
            return minutes + " min"
        return Math.floor(minutes / 60) + " h " + (minutes % 60) + " min"
    }

    function distance(meters) {
        if (meters >= 1000)
            return (meters / 1000).toFixed(1) + " km"
        return Math.round(meters) + " m"
    }
}
