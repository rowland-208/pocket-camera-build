# Keychain camera progress

## 1. USB capture and storage

- Built and flashed Arduino firmware for the Seeed Studio XIAO ESP32S3 Sense with OPI PSRAM. The camera driver read sensor PID `0x3660`, identifying the installed module as OV3660. Earlier notes assumed OV2640.
- Verified capture and retrieval over USB with an empty microSD slot. The latest JPEG is saved in onboard LittleFS and replaced on each successful capture. Persistence across a reset still needs a dedicated check.
- The firmware can archive each shot as a numbered JPEG when a FAT32 microSD card is present at startup. Card archiving has yet to be tested on hardware.
- USB commands are `p` for 800 × 600, `h` for 1600 × 1200, and `g` to retrieve the latest onboard JPEG. [Build and test instructions](README.md)
- The first capture after changing resolution could contain a malformed JPEG. Discarding extra frames after a switch produced clean JPEGs in both directions in the comparison run.

## 2. Image quality

- The initial JPEG had a green cast, low contrast, and some softness. The 1600 × 1200 version looked better in the same-scene comparison and is the preferred capture size. It is the highest size tested so far on this OV3660 module.
- Stronger sharpening made the softness look less natural. The lens may limit detail. The approved profile uses mild sharpening and a very small warmth adjustment.
- The Mac preview established the approved look. The flashed firmware now applies it to both USB capture sizes. The `r` command captures a full-resolution sensor JPEG for comparison.

| Step | Approved setting |
|---|---|
| Linear RGB channel gains | Red 1.015, green 0.85, blue 0.98 |
| Contrast after converting back to sRGB | Sigmoidal contrast 3, midpoint 45% |
| Sharpening on Lab lightness | Radius 0 (automatic), sigma 0.8, amount 0.55, threshold 0.025 |

[Approved full-resolution preview](comparison-1600x1200-warm.jpg) · [Original full-resolution JPEG](comparison-1600x1200-original.jpg) · [Resolution comparison](comparison-side-by-side.jpg)

## On-device pipeline design

The approved 1600 × 1200 preview is the visual reference for the built-in **Default** preset. Controls are offsets from this look. Zeroed sliders and a diagonal custom tone curve restore the approved look. Default is read-only.

1. **Capture and decode.** Capture the sensor JPEG at 1600 × 1200 and decode it for processing. Keep a source JPEG for the configurator's test shot so adjustments always start from the same pixels.
2. **Color.** Apply the approved RGB gains in linear light. Expose warmth, green–magenta tint, and individual RGB offsets. Convert back to sRGB before tone mapping.
3. **Tone.** Apply the built-in contrast curve, followed by an optional user curve. The editor shows a diagonal curve at baseline because the editable curve is applied on top of the preset. Precompute both curves into a lookup table when settings change.
4. **Detail.** Sharpen lightness after tone mapping. Start with the approved radius, sigma, threshold, and amount. A zero sharpness offset gives the approved amount.
5. **Encode and save.** Encode the result once and use that JPEG for the onboard latest photo and optional microSD archive. If processing fails, save the sensor JPEG when possible and report the fallback.

The browser configurator should use the same stage order and parameter math for an interactive preview and histogram. A board-rendered preview is the reference for checking a recipe before saving. Opening a preset loads an editable working copy. Saving writes a named user preset to the board. Selecting an active preset persists the choice across restart, and selecting Default restores the built-in look without deleting user presets. Store versioned settings records separately from photo files.

An RGB888 frame at 1600 × 1200 takes about 5.5 MiB before JPEG buffers and processing workspace. The board has 8 MiB of PSRAM. Prototype with bounded working buffers, including neighboring rows for sharpening, and measure peak memory and end-to-end shutter time. Compare the device output against the approved preview before finalizing the browser controls or locking the recipe.

### Hardware results

- Compiled and flashed the pipeline, captured both resolutions over USB, retrieved the onboard files, and decoded them without warnings.
- Processing took approximately 4.25 seconds at 1600 × 1200 and 1.08 seconds at 800 × 600, excluding capture and storage. PSRAM free space reached a low-water mark of about 1.31 MiB in this run. Recheck the memory margin once Wi-Fi and viewer mode are integrated.
- Color and contrast use lookup tables. The firmware approximates Lab lightness sharpening with a three-row luma filter to fit in memory. [On-camera full-resolution result](device-default-1600x1200.jpg) · [Desktop reference and camera result side by side](device-profile-comparison.jpg)
- Firmware accepts offset settings and an optional tone table through the pipeline API. The browser editor, board preview endpoint, and persistent user presets remain part of viewer mode.

### Speed benchmark

- Unprocessed sensor JPEGs took zero software processing time. In the first benchmark run, 1600 × 1200 capture plus onboard save took 0.80–1.20 s.
- The first experimental `f` preset applied cloudy white balance and contrast in the sensor and reuses its JPEG. Applying the settings took 4 ms, and subsequent captures in that mode required zero software processing. Shutter-to-save took 0.85–1.56 s over two runs. The fast preset has a different look and does not apply the custom tone curve or sharpening.
- A full-resolution Default shot spends about 1.27 s decoding, 1.28 s on adjustments, and 1.69 s encoding. Staging the sharpening rows in internal RAM increased adjustment time to 1.40 s, so that change was reverted. [Sensor JPEG, Fast, and Default comparison](device-speed-comparison.jpg)

### Hardware gamma and sharpening

- The first OV3660 hardware gamma preset (`f`) uses cloudy white balance, the sensor gamma curve with the approved contrast folded into its 15 knots, and mild manual edge enhancement. Switching away restores the previous gamma and sharpening registers.
- At 1600 × 1200, entering Fast took 37 ms to program the sensor and 465 ms including capture and frame settling. The next shot captured in 93 ms with zero software post-processing. Shutter-to-onboard-save took 1.46 s and 1.10 s respectively.
- Verified clean JPEGs for the sensor, hardware profile, and software Default. [Hardware profile comparison](device-hardware-comparison.jpg) shows those three outputs left to right.

### Fast color and detail tuning

- The cloudy preset produced a strong yellow cast. Restored automatic white balance and composed the OV3660 color matrix with RGB gain corrections. In the final indoor test, Fast and software Default differed by less than 0.13 percentage points in each image-wide mean RGB channel.
- A second pass strengthened the sensor edge enhancement and lowered the sensor JPEG compression setting from 12 to 9. Small print looks crisper than in the first pass, with some remaining softness relative to software Default.
- Final Fast timings at 1600 × 1200 were 53 ms to program the preset, 438 ms including first capture and settling, and 106 ms for the next capture. The next shot took 1.35 s to save onboard. Color matching has been checked in one indoor scene.
- [Final Fast JPEG](device-fast-tuned.jpg) · [Fast and Default comparison](device-fast-tuned-comparison.jpg) · [Full-size detail crops](device-fast-tuned-detail.jpg)

### Onboard write latency

- Timed open, write, close, and rename separately. For roughly 85 KB Fast JPEGs, the write call took 0.88–1.03 s. The other operations usually took tens of milliseconds combined, with one rename near 97 ms.
- A temporary flash trace measured 21 synchronous 4 KiB sector erases per Fast JPEG. Erase calls used 0.64–0.79 s, programming calls 0.20–0.21 s, and flash reads about 14–16 ms. Flash erase is the dominant cost. Background pre-erasure could remove that cost from the shutter path.
- The firmware reports separate save timings for LittleFS and microSD. No card was mounted for this test. The current Arduino SD default is 4 MHz SPI, so 85 KB takes about 170 ms of payload transfer alone, before filesystem overhead and card busy time. A card benchmark should measure both typical and worst-case archive time and distinguish SD-only timing from the current sequential onboard-plus-SD path.

### PSRAM preview and microSD archive

- The current firmware keeps one JPEG in PSRAM for USB retrieval with `g`. Each capture replaces it, and reset or power loss clears it. Photos are written to microSD only when a card mounted at startup. Routine captures skip the onboard LittleFS write.
- Verified empty RAM after flashing, then captured and retrieved Fast, sensor, and Default JPEGs without a card. Fast reached RAM in 486 ms after switching modes and 125 ms on the next shot. Repeated full-resolution Default captures also succeeded.
- The firmware reports separate shutter-to-RAM and shutter-to-microSD timings. A read-only slot probe initialized the inserted card and read its partition boot sector. The card is exFAT, which the installed Arduino FatFs build does not support. Numbered photo persistence and timing still need testing with a FAT32 card.

### exFAT card test

- Replaced Arduino SD with SdFat 2.3.0 and its FAT32/exFAT interface. The existing 64 GB exFAT card mounted without reformatting, using the same 4 MHz SPI wiring.
- Captured two 1600 × 1200 Fast JPEGs and archived them as `/photos/IMG_000001.JPG` and `/photos/IMG_000002.JPG`. Both files read back byte-for-byte identical to the RAM copies after a reboot.
- The first shot took 478 ms to RAM and 814 ms to microSD, including the switch into Fast. The second took 121 ms to RAM and 458 ms to microSD. Card save operations took about 332–333 ms for the two roughly 80 KB JPEGs. This run verified exFAT, with FAT32 hardware testing still open.

### Faster microSD writes

- Changed SdFat from 4 MHz shared SPI to 20 MHz dedicated SPI. The microSD slot is the only SPI device in the current assembly. If the first mount fails, the firmware retries at 4 MHz in shared mode.
- On the same 64 GB exFAT card, four roughly 80 KB Fast JPEG saves took 164–191 ms for open through rename, down from 332–333 ms at 4 MHz. With Fast already active, shutter-to-card was 284–304 ms. The first shot after switching modes took 596 ms end to end. All four archived files matched their RAM JPEGs byte for byte after a reboot.

## 3. Shutter button and sleep

- Wired a normally open shutter between D1 (GPIO2) and GND and a battery to BAT+/−. The board powered up from the battery.
- Flashed active-low D1 shutter firmware with 20 ms debounce and 1600 × 1200 Fast capture. GPIO2 low is the deep-sleep wake source. The wake path requests one shot.
- Implemented a one-minute idle timer after capture and save. Sleep waits for button release. Verified an exFAT save over the USB test shutter and confirmed that the bench sleep command drops USB.
- Verified D1 wake from deep sleep with USB attached. The USB port returned, the board reported an exFAT archive save, and the latest RAM JPEG decoded at 1600 × 1200. The reported 311 ms covered capture and archive, excluding any time before the capture routine ran.
- Check that a held button and contact bounce do not trigger duplicate captures or an immediate wake after going to sleep. Define when a long press takes precedence over a shot so it can enter viewer mode in the next phase.
- Verify wake, repeated captures, and idle sleep over USB. Measure standby draw during the battery phase.

### Status light

- Uses the built-in single-color LED on GPIO21. A short pulse signals awake and idle without a card. With a card mounted, SdFat owns GPIO21 because it doubles as chip select. An earlier attempt to drive the LED with a mounted card caused a save failure on the bench.
- [Onboard LED states](README.md#onboard-status-light)

## 4. Wi-Fi configurator and photos

- A two-second shutter hold starts the password-protected **Keychain Camera** access point at **http://192.168.4.1**. A short press captures on release, so holding the button avoids an extra archive photo. The USB command `v` starts this mode for bench testing.
- The configurator uses the OV3660 Fast path. Offset sliders and a three-point custom curve modify the sensor's tuned color matrix, gamma and edge enhancement. Sync applies the recipe, waits for a fresh frame, and returns a sensor JPEG. The browser also offers an approximate live preview as sliders move.
- Default is read-only. Six named user presets and the active selection are stored in NVS. Photos are grouped into rolls of 36 consecutive photo numbers, with a two-column contact sheet, a ZIP download, and confirmed roll deletion.
- Flashed the configurator build and verified startup, the exFAT mount, and access-point startup over USB. The photo gallery worked in a phone browser. A reported black sync preview prompted a separate JPEG endpoint and native image display. A firmware HTTP loopback test returned status 204 for sync and 200 for preview, with all 115,017 JPEG bytes matching the RAM buffer. The configurator now captures a preview on load, keeps it pinned, and uses a single Capture button. Deleted roll numbers are reserved for that card to keep later photos out of an old roll. Flashed this build, verified a new Fast JPEG saved to the card, and tested the generated ZIP with two real JPEGs. The roll interface and delete action still need a live browser check.
- The access point has a fixed five-minute session. A two-second shutter hold resets the countdown, and browser activity does not extend it. The configurator displays the timer and requires a horizontal touch gesture to change sliders. [Connection instructions](README.md#wi-fi-configurator-and-photos)

### Standby power

- Added OV3660 software standby and camera driver shutdown before deep sleep. The firmware also closes the microSD session. The card still receives power while the board is asleep because its supply is wired to the expansion board’s 3.3 V rail. Changed D1 wake to EXT1 so the RTC peripheral domain can power down, and removed the extra idle minute after a viewer session when the capture idle interval has already elapsed.
- Battery current has not been measured. At 1100 mAh, three months requires about 0.5 mA average before battery and usage losses. Measure current on battery power after deep sleep, with and without the microSD card, to decide whether peripheral power gating is needed.

## Later phases

- Add a battery and verify untethered capture, wake latency, and standby current.
- Design and 3D-print the housing around the tested assembly.

## Film looks in the configurator

- Added the 12 stocks in the [Cultured Kiwi comparison](https://www.culturedkiwi.com/best-35mm-film/). Selecting a roll captures a new preview and saves that built-in look for the shutter. The original Fast profile is available as Default. Advanced options still expose the sliders, tone curve, and six custom preset slots. Firmware reads existing custom presets from the previous storage format.
- Color looks use the existing OV3660 color gains, gamma curve, and edge strength. HP5 Plus and APX suppress chroma in the same sensor color matrix. The shutter uses the sensor JPEG path for every film look, with no extra pixel processing. The ISO numbers identify the original film stocks.
- Starting references for the color recipes include [C200](https://www.lomography.es/films/871961353-fujicolor-c200/photos), [ColorPlus](https://witandfolly.co/kodak-colorplus-200-review/), [Gold](https://talkativephotographer.com/film-samples/kodak-gold-200), [Pro 400H](https://casualphotophile.com/2018/11/28/fujifilm-fujicolor-pro-400h-film-profile/), [Lomography 400](https://www.lomography.com/films/871962490-lomography-color-negative-400/photos), [Portra](https://analogicafotografia.com/en/blogs/analog-film-photography-blog/kodak-portra-400-film-sample-photos), [UltraMax](https://thedarkroom.com/film/ultramax-400/photo-gallery/), and [Ektar](https://www.lomography.com/homes/simonshooting_film/albums/2443491-kodak-ektar-100).
- Monochrome and slide references include [HP5 Plus](https://thedarkroom.com/film/hp5-plus-400/photo-gallery/), [APX](https://toucantakesoff.com/agfa-apx-400-35mm-film/), [Velvia](https://analoguewonderland.co.uk/products/fuji-velvia-film-35mm-colour-iso-50), and [Provia](https://talkativephotographer.com/film-samples/fujichrome-provia-100f).
- Recipe values are first-pass visual estimates. The existing gains and tone points approximate broad color balance and contrast. The first pass was developed from film scan galleries and a previous camera JPEG before USB access was restored.
- Compared browser-side approximations using the last saved camera JPEG and adjusted the Lomography, Ektar, and APX starting recipes. A mocked browser check passed for startup capture, film selection, advanced adjustment, return to Default, and entry into Photos. The ESP32-S3 firmware build passed.
- After restoring USB, captured Fast Default and all 12 film looks at 1600×1200 in the bedroom with the OV3660. Reduced the pink cast in Portra and Lomography, softened Velvia's highlights, and widened the contrast difference between HP5 and APX. Recaptured the full set after tuning. Both monochrome JPEGs decoded with zero saturation. The [contact sheet](film-camera-contact-sheet.jpg) shows the final sensor captures.
- Film changes and capture to RAM took 456–522 ms in the second USB pass, including 86 ms of sensor setup. A consecutive capture with Provia already loaded took 84 ms to RAM in the first pass, with zero setup time. These measurements exclude SD writes and Wi-Fi transfer.
