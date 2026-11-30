# EDIOS Camera

## Run the firmware and viewer

1. Open `firmware` as a folder in VS Code. Run **ESP32: Build**, **ESP32: Flash**, then **ESP32: Monitor**. The serial tasks default to `/dev/ttyUSB0`.
2. Check the monitor for the detected sensor and `First JPEG: 320 x 240`. Join **EDIOS-Camera** on Fedora using the password printed by the board. The board generates and saves a unique password on the first access-point startup. Resets and application updates reuse it. A full flash erase clears it. The direct connection uses `192.168.4.1`.
3. From `viewer`, run `npm ci` once and `npm start` to open the app. Use **Capture JPEG**, then **Save JPEG** or **Start live view**.

If direct Wi-Fi captures work but live view times out on Fedora, disable power saving for the `EDIOS-Camera` Wi-Fi profile and reconnect. The hardware test passed with that per-network setting.

For an existing 2.4 GHz WPA2/WPA3 network, use **ESP32: Configure** → **EDIOS Camera** to set an SSID and passphrase before flashing. Enter the IPv4 address reported by the monitor in the viewer. The build stores these optional settings in local `sdkconfig` and in the firmware image.

## Camera endpoints

| Request                            | Response                                                        |
| ---------------------------------- | --------------------------------------------------------------- |
| `GET http://<camera-ip>/capture`   | One `image/jpeg` snapshot                                       |
| `GET http://<camera-ip>:81/stream` | Live `multipart/x-mixed-replace` MJPEG for one viewer at a time |

The firmware validates a startup JPEG before starting Wi-Fi. The viewer enables live view after it decodes a snapshot from the selected address.

## Hardware

`firmware/main/board_pins.h` matches the DVP and SCCB table for the ESP32-S3-CAM N16R8 pictured by the seller. The listing specifies an OV3660 module. Espressif’s driver probes the attached sensor at boot. The firmware uses a 20 MHz XCLK and leaves the optional PWDN and RESET lines undriven. The build uses ESP-IDF 5.5.6, Espressif’s `esp32-camera` 2.1.7, 16 MB flash, and octal PSRAM. [Board listing and pinout](https://store.fut-electronics.com/products/esp32-s3-cam-n16r8-wi-fi-amp-bluetooth-camera-development-board-16mb-flash-8mb-psram) · [Espressif camera component](https://components.espressif.com/components/espressif/esp32-camera/versions/2.1.7/readme)

## Test the INMP441 in a browser

Power off before wiring. Use the GPIO labels on the ESP32-S3-CAM itself.

| INMP441 breakout         | Frame pod default       | Startup guide alternative |
| ------------------------ | ----------------------- | ------------------------- |
| VDD                      | ESP32 3.3 V             | ESP32 3.3 V               |
| GND and L/R              | ESP32 ground, left slot | ESP32 ground, left slot   |
| SCK                      | GPIO41                  | GPIO14                    |
| WS                       | GPIO40                  | GPIO21                    |
| SD (microphone data out) | GPIO39                  | GPIO47                    |

The frame sensor-pod map is the firmware default. Set **ESP32: Configure → EDIOS Camera → INMP441 microphone pin map** to the startup-guide option if that is how the pod is wired. Confirm that the selected pins are exposed and free on your board. GPIO39–41 also serve external JTAG when that interface is in use. If your microphone breakout lacks an SD pull-down, the INMP441 datasheet specifies 100 kΩ from SD to ground. Use the ESP32's 3.3 V output for the mic even if the pod receives 5 V at J1.

1. Build and flash the firmware with the camera and microphone attached. Join **EDIOS-Camera** using the password printed by the board, or use the board's reported address if it joined your Wi-Fi.
2. Open **http://192.168.4.1/microphone** for a direct connection, or `http://<board-ip>/microphone` on your network. The page shows the GPIOs selected by the running firmware.
3. Click **Record 3 seconds** and speak near the microphone. Play the clip and check the waveform. The page flags a flat clip or clipping. If the clip stays flat, check the 3.3 V supply, common ground, SCK and WS wiring, SD to the selected ESP32 input, and L/R to ground.
4. Repeat the recording while the camera viewer is streaming to check both peripherals together.

The driver captures the left slot of standard Philips I²S using 16 kHz sampling and two 32-bit slots per frame. It discards the microphone's startup samples, converts the signed audio to 16-bit mono, and returns a WAV file. The recording stays in memory on the device until sent to the browser. The browser can play or save it. It uses the board's microphone without requesting access to your computer's microphone.

[INMP441 datasheet](https://product.tdk.cn/system/files/dam/doc/product/sw_piezo/mic/mems-mic/data_sheet/inmp441.pdf) · [ESP-IDF I²S reference](https://docs.espressif.com/projects/esp-idf/en/release-v5.5/esp32s3/api-reference/peripherals/i2s.html)

`source ~/esp/esp-idf/export.fish`

## YOLO object detection

The Electron viewer can show YOLO11n bounding boxes, class labels, and confidence scores in its camera preview. Inference runs on the laptop. The viewer requests a fresh JPEG from the ESP32 after each inference pass.

From the repository root, install the dependencies and run the offline image demo once while you have internet access. The first run downloads the pretrained model weights into the `yolo` directory.

```sh
cd yolo
python3 -m venv .venv
.venv/bin/python -m pip install -r requirements.txt
.venv/bin/python detect.py --image ../first-frame.jpg --output /tmp/edios-yolo.jpg
```

Still connected to the internet, run `cd ../viewer` and `npm ci` once to install Electron. Join **EDIOS-Camera** on Wi-Fi and run `npm start` in `viewer`. Enter the camera IP and click **Start YOLO**. The detections appear in the camera preview. Click **Stop YOLO** to exit detection mode.

For a standalone preview, run the following from `yolo`. Press **q** or **Esc** to exit.

```sh
.venv/bin/python detect.py --address 192.168.4.1
```

Use a well-lit subject such as a chair or bottle to demonstrate detection. The included first frame is for checking that the model runs and writes an image, and may yield zero detections.

[Ultralytics YOLO11 documentation](https://docs.ultralytics.com/models/yolo11)

## Pico motor bench voice controls

Both boards must be reachable from the laptop at the same time. Join the Pico's **EDIOS-Bench** Wi-Fi. Use the ESP32's existing station mode to join that network and enter its assigned IPv4 address in the camera viewer. The Pico dashboard uses `192.168.4.1` and the ESP32 must have a different address.

Install the offline speech decoder before joining the bench network. From the repository root:

```sh
python3 -m venv voice/.venv
voice/.venv/bin/python -m pip install -r voice/requirements.txt
cd viewer
npm ci
npm start
```

1. Remove all propellers and secure the motors. In Electron, click **Open Pico voice controls**. Use the existing Pico bench controls to choose the motor and pulse and satisfy the displayed permit or arm requirements.
2. Click **Listen for Start or Stop** and say one command. **Start** requests the dashboard's **Run** action. **Stop** requests its **Stop** action. The dashboard applies its existing motor controls and watchdog. A voice-started run also requests Stop after six seconds. The dashboard's physical and manual stop controls are available throughout.
3. Keep the Pico dashboard visible and focused. The existing dashboard stops its run when the window loses focus.

The Pico must already be running firmware with the web dashboard and ESC bench feature enabled. Neither board needs source changes for this feature.
