# arduino_r4_cpu_monitor
A simple Arduino R4 WiFi sketch and companion program for displaying CPU loads of computers over a network.

## Background
The Arduino UNO R4 WiFi has an 8x12 LED matrix that can be used for various purposes, most commonly as a simple text/image display or ticker. When combined with a helper script, it's pretty straightforward to use the R4's LED matrix to display system loads for computers over a network. On this particular setup, you get to monitor 8 devices, each of which uses a row on the LED matrix as a reverse stamina bar of sorts. The load to LED conversion is done as `round(load% × 12 / 100)`. (Of course, you can go in the opposite direction and monitor 12 devices with 8 LEDs each, but that's an exercise left to the reader, or maybe the reader's coding agent of choice; I had Claude write this for me.)

## Setup

### Arduino sketch
Before you flash the sketch, make sure you edit `config.h` and fill in the WiFi SSID, the WiFi passphrase, and the IPs and ports you want to query. You can also change the polling interval (default 10 minutes), timeout period (5 seconds), and LED flashing frequency (or more precisely, its period).

### CPU agent
`cpu_agent.py` is a helper script (in Python) that displays the system load over HTTP on 0.0.0.0:9876. It uses the [psutils](https://psutil.readthedocs.io/stable/) library.
`cpu_agent.service` is a Systemd service that you can install to have `cpu_agent.py` run on startup. Run `sudo cp cpu_agent.service /etc/systemd/system/`, edit the ExecStart path inside the file, then `sudo systemctl enable --now cpu_agent`.

## Caveats
Per Claude:
> ### A note on connect-time blocking:  
> `WiFiClient::connect()` is synchronous, so if a machine is completely unreachable (no TCP RST, just silence), the Arduino may block for up to ~10 s on that entry before the library times out — the flash for that row will freeze briefly. All other rows are unaffected since they've already been updated or haven't started yet. Raising `HTTP_TIMEOUT_MS` beyond the library's internal connect timeout won't help; lowering it to e.g. `3000` will make the sketch skip unresponsive hosts faster.

## License
Don't know if agent-generated code is copyrightable, but if it is, this code is released under the MIT license.
