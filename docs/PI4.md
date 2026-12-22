# Raspberry Pi 4 B and Pi 400

BMSpectrum runs on the Pi 4 B and Pi 400 as a 64-bit kernel,
`kernel8-rpi4.img`. The emulator, menus, USB keyboards and gamepads,
networking and the web UI work as on the Pi 3.

Pi 4 support comes from [BMA800XL](https://github.com/aminch/bma800xl)
1.1.0, by way of BMCoco, which BMSpectrum is a fork of. BMA800XL's picture is
8-bit with a palette; this copy of the display code (`src/av/video.cpp`,
`src/av/scaler.cpp`) takes RGB565 instead, as BMCoco's does.

BMSpectrum hasn't been run on a real Pi 4 yet: what this page says of the
hardware is from BMA800XL and BMCoco, whose drivers these are.

## How it differs from the Pi 2 and 3

| | Pi 2 and 3 | Pi 4 B and Pi 400 |
|---|---|---|
| Kernel | 32-bit | 64-bit, with Circle's `armstub8-rpi4.bin` |
| Picture | VideoCore dispmanx layer | BMA800XL's display driver, or the firmware's framebuffer |
| Smooth scaling | The GPU | The display hardware's scaler (the HVS) |
| CRT shader | crt-pi on the GPU | crt-pi recalculated on the ARM cores |
| Sound | VideoCore audio service | HDMI (either port) or the Pi 4 B's headphone jack |

The emulator itself (`src/port/`) is the same on every board.

## Picture

BMA800XL has its own driver for the Pi 4's display hardware
(`src/kms/pi4/`). It takes over the HDMI port in use (HDMI0 if both are),
shows the Spectrum's picture through the HVS, the Pi's hardware scaler, and can
run the display at exactly the Spectrum's frame rate. It is chosen with
`video_driver` in `cmdline.txt`:

| `video_driver` | What it does |
|---|---|
| `kms` (default) | As `hvs`, and also sets the video mode so the display runs at the machine's rate: 50.08 Hz for a 48K, 50.02 Hz for a 128K, switching when the machine does. This works for 720p and 1080p when the display lists the 50 Hz mode (60 Hz for the NTSC machines), and when the machine's rate is within the 0.5 % HDMI allows; if it is just outside, the display is set to the standard 50 or 60 Hz mode. A display that has no 50 Hz mode stays at 60 Hz, and the emulator keeps the Spectrum's own speed. |
| `hvs` | Keeps the mode set in `config.txt`. Use it for a TV that goes blank for a while when the refresh rate changes. |
| `firmware` | The firmware's framebuffer, with the picture scaled by the ARM. Use it if the others give trouble. |

If something isn't as expected (an unknown mode, a step that doesn't
complete), the driver falls back to the firmware's mode or framebuffer.
The log (serial, or `bmspectrum.log`) shows what happened.

The driver was written by examining the Linux `vc4` driver and the BCM2711
device tree, documenting the hardware's behaviour, and writing BMA800XL's
own code from that.

A bare metal kernel can't use the Pi 4's OpenGL ES, so BMSpectrum drives the
Pi 4's 3D GPU itself (`src/v3d/`, from BMA800XL 1.2.0) to draw the
smooth and CRT pictures (`smooth`, `crt_shader`, `crt_curvature`):
crt-pi, with the settings BMSpectrum uses on the Pi 3, at up to 1080 lines and
scaled up to fill larger screens. If the GPU doesn't start or can't draw a
picture, ARM cores 1 to 3 draw it instead (`src/av/scaler.cpp`; up to 1080
lines, 720 with curvature and smooth both on); `crt_gpu=0` always uses the
ARM. The log's `v3d:` lines and *Drawn by* line say which. `crt_gpu_test=1`
also compares the GPU's pictures with the ARM's at start up.

The CRT shader looks best at 1080p: `hdmi_mode=16` in `config.txt`
(or `hdmi_mode=31`, 50 Hz). At 720p a Spectrum line is only three pixels
high, which curvature turns into faint rings. Sharp pixels are shown at whole
multiples of the Spectrum's size, so at 1080p they have black bars above and
below.

## Sound

`audio_out` chooses where the sound goes:

- `auto` (the default): HDMI, on the port the display is plugged into
  (HDMI0 if both are); the headphone jack if the display takes no sound.
- `hdmi`.
- `headphones`: the Pi 4 B's 3.5 mm jack. The Pi 400 has none.

## Shut Down

*Shut Down* (menu, web UI, or a keyboard's power key, which is Fn+F10 on
the Pi 400) halts the Pi the way Linux powers it off. The Pi 400 switches
itself off; Fn+F10 turns it back on. The Pi 4 B halts; unplug it, or
connect GPIO3 to ground, to start it again.
