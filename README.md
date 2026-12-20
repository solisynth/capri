# CAPRI # 
[![Firmware build](https://github.com/solisynth/capri/actions/workflows/firmware-build.yml/badge.svg?branch=main)](https://github.com/solisynth/capri/actions/workflows/firmware-build.yml)
[![Firmware unit tests](https://github.com/solisynth/capri/actions/workflows/firmware-tests.yml/badge.svg?branch=main)](https://github.com/solisynth/capri/actions/workflows/firmware-tests.yml)
[![Schematic ERC](https://github.com/solisynth/capri/actions/workflows/hardware-erc.yml/badge.svg?branch=main)](https://github.com/solisynth/capri/actions/workflows/hardware-erc.yml)

### Entwined Dual Switching Sequencer ###

<p align="center">
  <img src="pictures/capri_front_hand.JPG" alt="CAPRI front panel" width="50%">
</p>

CAPRI is a dual output, eight-step sequencer and sequential switch built for both CV sequencing and processing audio-rate signals.
Each sequencer channel has its own sequence length and reset input, so the two channels can run at different lengths and drift in and out of phase.
Additionally, a rotary offset knob can shift the second channel by a certain amount of steps in relation to the first channel, deepening pattern complexity.

The 8 steps are shared between the two channels and can be distributed across them in any configuration and/or overlap. With nothing plugged into the step inputs, each step’s output voltage is set by the corresponding potentiometer, just like any sequencer. (Static range can be 1V, 2V, 5V or 10V)
However, each step’s static voltage can be replaced by patching anything into the step input, now operating as a sequential switch. In this case, the potentiometers work as attenuators.
Both types of operations can be mixed freely with each other.

Since CAPRI’s signal path is 100% analogue, there are no limits on what can be patched into the step inputs. The DC-coupled inputs accept any signal up to 20kHz, so you can freely explore audio rate shenanigans in your system. Turn it into an oscillator sequencer, or use it to control FM amount in complex oscillator patches.
Even the clock input can accept an audio rate clock, turning CAPRI into an oscillator itself, or having it inflict synced audio rate modulation to other modules.
No limits here!

Gates are turned on/off with the step buttons and are also shared between the two channels, with the gate length being CV controllable, enabling more varied rhythms.
Cross-patching is also possible, using one channel to control the gate length for the other. 

While being able to perform lots of more experimental tasks, CAPRI has everything a classic sequencer needs. Multiple playback modes (forward, reverse, pingpong & random) CV control over start/stop and reset(s), a stable internal clock generator and manual buttons for start/stop, step and reset, to aid in fine tuning your sequences.

## Get one
CAPRI is available as a DIY kit from [Solisynth](https://solisynth.com/product/capri-diy-kit/).
All SMD parts come pre-soldered. You solder the through-hole parts (jacks, potentiometers, LEDs, buttons, switches and the power header), assemble the module and flash the firmware over USB.

## Features
- 8 shared steps with individual audio/CV input per step
- DC-coupled step inputs (audio rate enabled)
- Fully analogue signal path
- Unquantized voltage or step input attenuation per step
- Dual CV outputs
- Static voltage range switch (1V, 2V, 5V, 10V)
- Dual gate outputs with shared per-step gate toggle buttons
- Individual step length setting per sequencer output
- CV offset knob for channel 2
- Gate length control with CV input
- Playback modes: forwards, backwards, ping-pong, random
- Internal clock option
- External clock input and clock output
- Run input
- Reset input per channel
- Manual run, step, and reset buttons

## Specifications
| | |
|---|---|
| Width | 22 HP |
| Depth | 28 mm |
| Power +12 V | 100 mA |
| Power −12 V | 19 mA |

## Firmware

### Download
The latest firmware (`.hex` / `.bin`) is published on the [Releases](https://github.com/solisynth/capri/releases) page.

### Updating in the browser
The easiest way is the [Solisynth firmware updater](https://solisynth.com/firmware-updater/). It runs in Chrome or Edge, always offers the latest release and walks you through the update.

### Updating with STM32CubeProgrammer (fallback)
If the browser updater does not work for you, flash the firmware with ST's desktop tool instead:

1. Install [STM32CubeProgrammer](https://www.st.com/en/development-tools/stm32cubeprog.html) and download the `.hex` file from the [Releases](https://github.com/solisynth/capri/releases) page.
2. Connect the module to your computer with a USB-C cable. Hold the **BOOT** button on the PCB while switching on the Eurorack power, then release it. The module starts in its bootloader.
3. In STM32CubeProgrammer, select **USB** as the connection type, click **Connect**, open the `.hex` file and click **Download**.
4. Switch the power off and on again. The module starts with the new firmware.

### Building from source
The firmware runs on an STM32G0B1 and is built with CMake and the Arm GNU toolchain:

```sh
cd capri-firmware
cmake --preset Release
cmake --build --preset Release
```

The output is written to `capri-firmware/build/Release/`. Pushing a tag `fw-vX.Y.Z` builds and publishes a new release automatically.

### Running the tests
The sequencer, clock, gate, input and settings logic has unit tests that run on your computer, no module needed. They only need CMake and a C compiler:

```sh
cd capri-firmware
cmake -S tests -B build-tests
cmake --build build-tests
ctest --test-dir build-tests --output-on-failure
```

They also run on every pull request.

## Hardware
The schematics and PCB layouts are KiCad projects:

- `capri-main-pcb/`: main PCB
- `capri-frontpanel-pcb/`: front panel PCB (outline, holes and copper; without the front artwork, see [License](#license))

[Main PCB schematic (PDF)](https://github.com/solisynth/capri/releases/download/hardware-latest/capri-main-pcb.pdf), regenerated automatically from `main`.

Gerbers and BOMs can be generated from the KiCad projects.

## Repository structure
| Folder | Contents |
|---|---|
| `capri-main-pcb/` | KiCad project for the main PCB |
| `capri-frontpanel-pcb/` | KiCad project for the front panel PCB |
| `capri-firmware/` | STM32 firmware (CMake / STM32CubeMX project) |
| `pictures/` | Photos of the module |

## License
CAPRI is open source:

- Hardware: [CERN-OHL-S-2.0](LICENSES/CERN-OHL-S-2.0.txt)
- Firmware: [GPL-3.0-or-later](LICENSES/GPL-3.0-or-later.txt)
- Documentation: [CC-BY-SA-4.0](LICENSES/CC-BY-SA-4.0.txt)

The front panel artwork (graphics and labels) is not part of this repository and is not open source: © Solisynth, all rights reserved. The same applies to the photos in `pictures/`, because they show the artwork.
The design files are open so you can build, repair and modify CAPRI. The artwork is kept back so the panel can't be copied one to one. If you build your own, design your own panel graphics: the front panel PCB has the outline and holes but no labels.

If you share a modified version or hardware built from these files, it has to stay open source under the same license.
"Solisynth", "CAPRI" and the Solisynth logo are not covered by these licenses: derivatives must use their own name and branding. See [LICENSE.md](LICENSE.md) for details.
