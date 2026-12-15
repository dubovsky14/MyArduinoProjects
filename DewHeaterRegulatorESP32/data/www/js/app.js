//time = [];
//temperature = [];
//humidity = [];

const maxPoints = 3600;

function createPlot(element, label, unit, color, values) {

    const options = {
        width: Math.min(900, window.innerWidth - 30),
        height: 300,

        scales: {
            x: { time: false }
        },

        axes: [
            { label: "Time [s]" },
            { label: unit }
        ],

        series: [
            {},
            {
                label: label,
                stroke: color,
                width: 2
            }
        ]
    };

    return new uPlot(
        options,
        [time, values],
        document.getElementById(element)
    );
}

const temperaturePlot = createPlot(
    "temperaturePlot", "Temperature", "°C", "blue", temperature
);

const humidityPlot = createPlot(
    "humidityPlot", "Humidity", "%", "red", humidity
);

const events = new EventSource("/events");

events.addEventListener("measurement", event => {

    const data = JSON.parse(event.data);

    // Clear old measurements if the ESP32 has restarted.
    if (time.length && data.time < time[time.length - 1]) {
        time.length = 0;
        temperature.length = 0;
        humidity.length = 0;
    }

    time.push(data.time);
    temperature.push(data.temperature);
    humidity.push(data.humidity);

    if (time.length > maxPoints) {
        time.shift();
        temperature.shift();
        humidity.shift();
    }

    temperaturePlot.setData([time, temperature]);
    humidityPlot.setData([time, humidity]);
});