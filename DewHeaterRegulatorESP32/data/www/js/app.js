const maxPoints = 3600;

function convertTimeFromBootToDateTime(timeFromBoot) {
    const date = new Date(timeFromBoot + boot_time_unix);
    return date;
}

let date_time_array = [];
function createPlot(element, label, unit, color, values) {
    date_time_array = time.map(t => convertTimeFromBootToDateTime(t));

    const options = {
        width: Math.min(900, window.innerWidth - 30),
        height: 300,

        scales: {
            x: { date_time_array: false }
        },

        axes: [
            { label: "Date Time" },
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
        [date_time_array, values],
        document.getElementById(element)
    );
}

const voltagePlot = createPlot(
    "voltagePlot", "Voltage", "V", "blue", voltage
);

const currentPlot = createPlot(
    "currentPlot", "Current", "A", "red", current
);

const chargePlot = createPlot(
    "chargePlot", "Total Charge", "Ah", "purple", charge
);

const temperaturePlot = createPlot(
    "temperaturePlot", "Temperature", "°C", "orange", temperature
);

const humidityPlot = createPlot(
    "humidityPlot", "Humidity", "%", "green", humidity
);

const events = new EventSource("/events");

events.addEventListener("measurement", event => {

    const data = JSON.parse(event.data);

    // Clear old measurements if the ESP32 has restarted.
    if (date_time_array.length && data.time < time[time.length - 1]) {
        date_time_array.length = 0;
        temperature.length = 0;
        humidity.length = 0;
        voltage.length = 0;
        current.length = 0;
        charge.length = 0;
    }

    date_time_array.push(convertTimeFromBootToDateTime(data.time));
    temperature.push(data.temperature);
    humidity.push(data.humidity);
    voltage.push(data.voltage);
    current.push(data.current);
    charge.push(data.charge);

    if (date_time_array.length > maxPoints) {
        date_time_array.shift();
        temperature.shift();
        humidity.shift();
        voltage.shift();
        current.shift();
        charge.shift();
    }

    temperaturePlot.setData([date_time_array, temperature]);
    humidityPlot.setData([date_time_array, humidity]);
    voltagePlot.setData([date_time_array, voltage]);
    currentPlot.setData([date_time_array, current]);
    chargePlot.setData([date_time_array, charge]);
});