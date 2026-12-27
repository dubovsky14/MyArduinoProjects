from bottle import Bottle, run, static_file, response, request
from pathlib import Path

import math
import time
import json
import re


app = Bottle()

DATA_DIR = Path(__file__).resolve().parent.parent / "data" / "www"

START_TIME = time.monotonic()

def get_header():
    with open(DATA_DIR / "html/header.html", encoding="utf-8") as f:
        return f.read()

def get_header_settings():
    with open(DATA_DIR / "html/header_settings.html", encoding="utf-8") as f:
        return f.read()

def get_footer():
    with open(DATA_DIR / "html/footer.html", encoding="utf-8") as f:
        return f.read()



def render_template(filename, variables=None):

    variables = variables or {}
    variables = variables.copy()
    variables["HEADER"] = get_header()
    variables["HEADER_SETTINGS"] = get_header_settings()
    variables["FOOTER"] = get_footer()

    html = (DATA_DIR / filename).read_text(
        encoding="utf-8"
    )

    def replace(match):
        key = match.group(1)
        return str(variables.get(key, ""))

    return re.sub(
        r"%([A-Za-z0-9_:./-]+)%",
        replace,
        html
    )


def get_measurement(t):

    return {
        "time": t,
        "voltage": 12.0 + 0.5 * math.sin(t / 20),
        "current": 1.0 + 0.3 * math.cos(t / 10)
    }


@app.get("/")
def index():

    measurement = get_measurement(
        time.monotonic() - START_TIME
    )

    n_points = 2000
    timeseries_time = [float(x + 0.01) for x in range(n_points)]
    timeseries_temperature = [math.sin(t / 20) for t in timeseries_time]
    timeseries_humidity = [math.cos(t / 10) for t in timeseries_time]
    timeseries_voltage = [12.0 + 0.5 * math.sin(t / 20) for t in timeseries_time]
    timeseries_current = [1.0 + 0.3 * math.cos(t / 10) for t in timeseries_time]

    return render_template("html/index.html", {
        "TIME": str(timeseries_time),
        "TEMPERATURE": str(timeseries_temperature),
        "HUMIDITY": str(timeseries_humidity),
        "VOLTAGE": str(timeseries_voltage),
        "CURRENT": str(timeseries_current),
        "CHARGE": str([1.0 + 0.1 * math.sin(t / 15) for t in timeseries_time]),
        "BOOT_TIME_UNIX": "1797452554",
    })

@app.get("/events")
def events():
    response.content_type = "text/event-stream"
    response.cache_control = "no-cache"
    return ""

@app.get("/output_control")
def output_control():

    measurement = get_measurement(
        time.monotonic() - START_TIME
    )

    return render_template("html/output_control.html", {
        f"OUTPUT_{i}": "0" for i in range(3)
    })

@app.get("/settings")
def settings():
    return render_template("html/settings.html", {})


@app.get("/access_point")
def access_point():
    return render_template("html/access_point.html", {})

@app.get("/diagnostics")
def diagnostics():
    return render_template("html/diagnostics.html", {
        "FREE_MEMORY": str("123"),
        "MIN_FREE_MEMORY": str("456"),
        "MAX_ALLOC_MEMORY": str("789")
    })

@app.get("/settings_time")
def settings_time():

    measurement = get_measurement(
        time.monotonic() - START_TIME
    )

    return render_template("html/settings_time.html", {
        "TIME_YEAR": "2026",
        "TIME_MONTH": "1",
        "TIME_DAY": "1",
        "TIME_HOUR": "12",
        "TIME_MINUTE": "13",
        "TIME_SECOND": "14"
    })


@app.route("/set_current_time", method="POST")
def set_current_time():
    # get the current time from the POST data
    time_year = request.forms.get("year")
    time_month = request.forms.get("month")
    time_day = request.forms.get("day")
    time_hour = request.forms.get("hour")
    time_minute = request.forms.get("minute")
    time_second = request.forms.get("second")
    print("Current time from POST data:", time_year, time_month, time_day, time_hour, time_minute, time_second)


@app.get("/add_network")
def add_network():

    measurement = get_measurement(
        time.monotonic() - START_TIME
    )

    return render_template("html/add_network.html", {
    })

@app.get("/saved_networks")
def saved_networks():

    networks_names = ["my_network_0", "my_network_1", "my_network_2", "ZWO_2600MC_Air", "ZWO_ASIAir_Pro"]
    networks_should_connect = [True, False, True, True, True]
    return render_template("html/saved_networks.html", {
        "NETWORKS_NAMES": ",".join(f'"{x}"' for x in networks_names),
        "NETWORKS_SHOULD_CONNECT": ",".join(["true" if x else "false" for x in networks_should_connect])
    })

@app.get("/download_logs")
def download_logs():

    logs_addresses = ["/logs/log_0.txt", "/logs/log_1.txt", "/logs/log_2.txt"]
    logs_unix_times = [1797452554, 1797452654, 1797452754]
    logs_sizes = [12425326, 123545, 156575]
    return render_template("html/download_logs.html", {
        "LOGS_ADDRESSES": ",".join(f'"{x}"' for x in logs_addresses),
        "LOGS_UNIX_TIMES": ",".join(str(x) for x in logs_unix_times),
        "LOGS_SIZES": ",".join(str(x) for x in logs_sizes)
    })


@app.get("/www/css/<filename:path>")
def serve_static_css(filename):

    return static_file(
        filename,
        root=str(DATA_DIR / "css")
    )

@app.get("/www/js/<filename:path>")
def serve_static_js(filename):

    return static_file(
        filename,
        root=str(DATA_DIR / "js")
    )

@app.get("/www/images/<filename:path>")
def serve_static_images(filename):

    return static_file(
        filename,
        root=str(DATA_DIR / "images")
    )



if __name__ == "__main__":

    run(
        app,
        host="127.0.0.1",
        port=8080,
        debug=True,
        reloader=True,
        server="waitress"
    )