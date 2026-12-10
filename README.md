# LoRaLab for STM32WL

<a href="https://www.st.com/en/evaluation-tools/nucleo-wl55jc.html">
  <img align="right" width="210" src="https://raw.githubusercontent.com/zephyrproject-rtos/zephyr/8dc3f856229ce083c956aa301c31a23e65bd8cd8/boards/st/nucleo_wl55jc/doc/img/nucleo_wl55jc.jpg" alt="ST NUCLEO-WL55JC LoRa development board">
</a>

Explore a point-to-point LoRa link with two **NUCLEO-WL55JC1** boards and one USB connection. Flash the same firmware onto both boards, leave one on battery power, and control the pair from the Windows range monitor.

**How live tuning works.** When you click **Apply to both boards**, the monitor sends the new settings over USB to the connected board. That board forwards them over the existing LoRa link in a dedicated 40-byte configuration packet. A packet type field tells the receiver which messages control the radio and which carry range measurements or button events. You can retune the remote board without plugging it in or reflashing it.

- Plot RSSI and SNR in both directions, with transmit power, timeouts and round-trip timing.
- Change spreading factor, bandwidth, coding rate, frequency, preamble and packet length. Set power and receiver gain separately on each board.
- Save profiles locally, log CSV data and reopen previous runs.

<br clear="right">

![LoRaLab plots signal strength in both directions as each board steps from 0 to 5 dBm](docs/images/range-monitor.png)

*During this 915 MHz test, Board 1 (teal) and then Board 2 (orange) increased transmit power from 0 to 5 dBm. The lower plot shows those steps. The upper plot shows what the opposite board received. Four red marks indicate missed replies.*

[Board photo via the Zephyr Project](https://github.com/zephyrproject-rtos/zephyr/blob/8dc3f856229ce083c956aa301c31a23e65bd8cd8/boards/st/nucleo_wl55jc/doc/img/nucleo_wl55jc.jpg)

### How the boards stay in sync

The remote board acknowledges the proposal on the old settings. Both radios then switch, exchange test packets in both directions and save the confirmed profile to flash. If the trial fails, they attempt to return to the previous settings. If the final acknowledgment goes missing, the USB board checks both profiles to find its peer.

## First run

You need two JC1 boards with suitable antennas, STM32CubeIDE 1.18.1, STM32CubeProgrammer, Windows PowerShell **7** (pwsh), and Python 3 with Tkinter (python.exe and pythonw.exe). The monitor uses the Python standard library. Attach antennas before powering the radios. The defaults target 915 MHz operation. Check local frequency, power and airtime rules before transmitting.

### Pair and build

1. Connect each board in turn through ST-LINK. In STM32CubeProgrammer read 12 bytes at **0x1FFF7590** in **32-bit word** view. Record the three hexadecimal words in ascending address order. These are MCU identifiers, separate from the ST-LINK serial number.
2. From the repository root run the following command, replacing all six example words with the readings. Label the boards 1 and 2 in that order.

   ~~~powershell
   python configure_pair.py --board1 11111111 22222222 33333333 --board2 44444444 55555555 66666666
   ~~~

3. Keep the generated pair_key.h private. It contains the IDs and a new random shared key. The generator refuses to overwrite it. Back it up if you want to reproduce the same pair.
4. Import firmware/LoRaButton as an existing project into a fresh CubeIDE workspace. Build Debug and flash the same Debug/LoRaButton.elf to both boards. A device with an unrecognized ID stops at startup. Rebuilding with a new key requires updating both boards.

### Run a test

1. Power both boards and connect either one to the PC. Close any serial terminal using that port.
2. Open **monitor/Range Monitor.cmd**, enter the USB COM port and leave the console open. The firmware reports the board number independently of the port.
3. Choose **Read pair**, wait for confirmation, then **Start test** on the USB board. Leave the remote in reply mode.
4. Start at 0 dBm with the antennas separated. Try changing one transmitter's power and watch the opposite receiver. A timeout means the round trip failed. Either direction could have been lost.

| Button | Action |
| --- | --- |
| SW1 | Toggle the other board's LED pattern |
| SW2 | Start or stop local probes |
| SW3 | Cycle local transmit power |

**Power loss and restart.** Each board saves its confirmed radio settings, local SW3 power changes and whether it was sending probes. An active test resumes automatically at the saved power. Keep antennas attached when powering up. Stop the test before unplugging if you want it to remain idle. Counters restart. Reopen the monitor if USB disconnected.

**Restore defaults.** Hold SW1 and SW2 together while resetting or powering up, then release both after startup. Repeat on each board to store Balanced at 0 dBm with probes stopped. For interrupted profile changes and flash details, follow the [monitor and recovery guide](firmware/LoRaButton/README.md). Logs and profiles stay local. Older logs without a board number use the original COM4 convention for Board 2.

## Scope and licensing

This is an experimental Windows desktop toolkit. The radio protocol authenticates frames with a shared key, sends data in the clear and lacks persistent replay protection. Keep it for testing.

The [MIT License](LICENSE) covers the original LoRaLab monitor, tools, independent application code and documentation. You can use, modify and distribute these contributions, including commercially, with the license notice.

The bundled firmware also contains ST, Arm and Semtech components under separate terms. Some ST code is restricted to use with ST hardware. See [license scope and third-party notices](THIRD_PARTY_NOTICES.md) before redistributing or porting the firmware.

## Roadmap

See [Future work](FUTURE_WORK.md) for adaptive telemetry scheduling, radio profile selection, loss recovery and the proposed experiments.
