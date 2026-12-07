# Keychain camera

A single-button digital camera built around the Seeed Studio XIAO ESP32S3 Sense.

## Stage 1 · USB shutter and photo storage

Send `p` over USB serial to capture an 800 × 600 JPEG or `h` to capture at 1600 × 1200. Both capture commands apply the built-in Default profile on the camera. Send `r` to capture a 1600 × 1200 sensor JPEG for comparison or `f` to try the OV3660 fast preset with automatic white balance, a tuned color matrix and gamma curve, and hardware sharpening. The fast preset uses the sensor JPEG directly. The serial monitor reports shutter-to-RAM time and, when a card is mounted, shutter-to-microSD time. Each shot replaces the latest JPEG in PSRAM for USB retrieval. The RAM copy is cleared by a reset or power loss. If a microSD card is available at startup, each shot is also archived under a distinct filename in `/photos` on the card.

Attach the Sense camera expansion board and use a USB data cable. The sketch requires OPI PSRAM. An optional FAT32 or exFAT microSD card can be inserted while the board is powered off. [Seeed camera and microSD setup](https://wiki.seeedstudio.com/xiao_esp32s3_camera_usage/)

With Arduino CLI and the Espressif ESP32 board package installed, run the following from this directory. The firmware uses ESP32 core 3.0.7 and SdFat 2.3.0.

```sh
board=esp32:esp32:XIAO_ESP32S3:PSRAM=opi
arduino-cli board list
arduino-cli lib install SdFat@2.3.0
arduino-cli compile --fqbn "$board" firmware/KeychainCamera
```

Set `port` to the XIAO's USB serial port from the listing, then upload and open the monitor.

```sh
port=/dev/cu.usbmodemXXXX
arduino-cli upload --fqbn "$board" --port "$port" firmware/KeychainCamera
arduino-cli monitor --port "$port" --config baudrate=115200
```

If the port is missing, check the cable. If the board needs manual bootloader entry, hold BOOT, tap RESET, release BOOT, and list the ports again. The port may change after upload. [Seeed board setup](https://wiki.seeedstudio.com/xiao_esp32s3_getting_started/)

1. Send `?` to check readiness. If initialization failed, reset with the monitor open to read the startup error.
2. Send `p` and wait for `OK RAM latest.jpg`.
3. Send `g` to print the latest JPEG as Base64. Copy only the data lines between `BEGIN JPEG` and `END JPEG`, then run the following on macOS to decode the clipboard and open the photo.

   ```sh
   pbpaste | base64 -D -o latest.jpg
   open latest.jpg
   ```

4. Take another shot and verify that `g` returns the new JPEG. Reset the board and confirm that `g` reports an empty buffer until the next capture.
5. When an SD card is available, boot with it inserted, take two shots, and check for distinct `OK microSD` paths. After the saves finish, unplug the board and open the JPEGs from the card.

## Physical shutter and sleep

Connect a normally open momentary switch between D1 (GPIO2) and GND. A short press captures one 1600 × 1200 Fast JPEG on release. A two-second hold starts the Wi-Fi configurator. When the shutter is released and the camera has been idle for about one minute, it enters deep sleep. The next press wakes it and takes a photo. Presses should be spaced far enough apart for the previous capture and any card save to finish.

For USB bench testing, send `z` with the shutter released to enter sleep immediately. Deep sleep disconnects the USB serial port and clears the RAM preview. Press the shutter to wake the camera, then reopen the monitor. Use a microSD card to retain photos across sleep. [ESP32-S3 sleep and RTC GPIO behavior](https://docs.espressif.com/projects/esp-idf/en/latest/esp32s3/api-reference/system/sleep_modes.html)

## Onboard status light

The XIAO's single-color user LED shares the microSD chip-select signal on GPIO21. With a card mounted, SdFat controls the pin and the LED follows card activity. With no card mounted, the firmware uses it as an awake indicator.

| Camera state | Onboard user LED |
|---|---|
| Awake and idle with no card mounted | Brief blink about every two seconds |
| Awake and idle with a card mounted | Off between card operations |
| Writing to microSD | Flashes with card activity |
| Deep sleep | Off |

The separate onboard charge light follows the charger. [Seeed pinout](https://wiki.seeedstudio.com/xiao_esp32s3_getting_started/)

## Wi-Fi configurator and photos

1. Hold the shutter for two seconds.
2. Join **Keychain Camera** with the password **keychain camera configurator**.
3. Open **http://192.168.4.1** in a browser. If your phone asks whether to stay on the network without internet, stay connected.
4. The configurator takes a preview when it opens. The image stays pinned above the scrolling controls. Use **Capture** to apply your adjustments and refresh the preview. These preview shots stay in RAM.
5. Choose **Save as active** to store a named preset on the board and select it after sleep or restart. Up to six user presets can be stored. **Use preset** applies and persists the selected preset. **Default** is read-only and restores the tuned Fast look.
6. In **Photos**, expand a numbered roll to see its photos two across. **Develop** downloads its JPEGs in a single ZIP. **Delete** removes the roll after confirmation. Each roll covers 36 consecutive photo numbers.

Wi-Fi runs for five minutes from startup. The upper-right countdown shows the remaining time. Hold the shutter for two seconds again to reset it to five minutes. Browsing does not extend the timer. On touch screens, drag sliders sideways to adjust them. Use the Shadows, Midtones, and Highlights sliders to edit the curve. When Wi-Fi closes, the camera sleeps if its normal one-minute capture idle interval has already elapsed. Send `v` over USB to start the access point for bench testing.

## Later stages

2. Take baseline photos in daylight and indoors, then tune the sensor settings and add post-processing based on those samples.
3. The D1 shutter firmware is implemented. Bench-test the physical switch, wake latency, and timed sleep.
4. Bench-test the Wi-Fi configurator and photo manager with a phone.
5. Add the battery and verify untethered capture, wake latency, and standby current.
6. Design and 3D-print the housing around the tested assembly.

## Build blog

The static GitHub Pages site is in [docs/](docs/). To preview it, run
`python3 -m http.server 8000 --directory docs` and open
[localhost:8000](http://localhost:8000). For GitHub Pages, select **Deploy from a
branch** and choose the branch containing this project and its **/docs** folder.

The firmware remains in `firmware/KeychainCamera`, and the enclosure source and
panel vectors are in `enclosure`. After changes to those files or this README,
refresh the downloadable bundle from the project root with:

```sh
rm -f docs/assets/pocket-camera-source.zip
zip -q -r docs/assets/pocket-camera-source.zip README.md firmware enclosure -x '*/.DS_Store'
```
