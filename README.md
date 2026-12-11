# Qualia Blob

A 4-inch tabletop display for the LAB animated blob. The 92 × 92 × 14 mm printed case holds an Adafruit Qualia ESP32-S3 (PID 5800) and a 720 × 720 non-touch RGB display (PID 5795). USB-C, two pill-shaped buttons, and a recessed Reset sit along one edge.

![Rounded enclosure and USB-side controls](media/qualia-side-buttons.png)

## Make the case

Open the [seven-part 3MF](enclosure/Qualia-Side-Buttons.3mf) in Bambu Studio. The plate includes the shell, rear tray, three button plungers, and two PCB washers. The buttons are separate objects for a contrasting filament. Insert them from inside the shell, with their faces pointing out. The tray guides their solid backs toward the board switches. The case uses M2 screws.

The [editable CadQuery model](enclosure/qualia_side_buttons.py) also exports a STEP assembly. With CadQuery 2.8 installed, run `python enclosure/qualia_side_buttons.py qualia.step` from the repo root.

## Run the animation

With the Qualia’s TinyUF2 drive mounted as `TFT_S3BOOT`, copy the [firmware](firmware/qualia-lime-bounce.uf2) onto it. The matching [application binary](firmware/qualia-lime-bounce.bin) is included for serial updates to an existing application slot. The board restarts in Classic. Tap **Up** to cycle modes, tap **Down** to pause or resume the whole scene, and hold **Up** to double the blob’s speed.

| Mode | What you’ll see |
| --- | --- |
| Classic | Warm-white blob on black. Hold Up for lilac. |
| Color Field | White blob over a background that cycles through six colors. |
| Color Beat | The blob changes color on each beat at 80 BPM. |
| Dot Grid | Black blob on white with fine gray dots. |
| Lime Grid | Lilac blob on white with acid-lime grid lines. |
| Lime Bounce | A black circle bounces across Lime Grid, passing in front of and behind the blob. |

![Lime Bounce animation](media/qualia-lime-bounce.webp)

Build from source in an activated ESP-IDF v5.5.2 shell.

```sh
cd firmware
idf.py build
python tools/make_uf2.py build/qualia_blob.bin build/qualia-lime-bounce.uf2
```
