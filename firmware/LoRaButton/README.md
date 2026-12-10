# LoRa range monitor with live radio controls

## Connect

1. Attach both antennas and power both boards. Only the base needs a USB data connection to the PC. The other board can run from a USB power bank.
2. Open Range Monitor.cmd in the monitor folder. Enter the connected board’s COM port. Leave the serial console open.
3. Select Read pair. Wait for Both boards confirmed. Select Start test on the base only. The other radio replies automatically.
4. Select a profile or edit the fields. Choose Apply to both boards. Wait for Applied and verified on both boards before moving farther away. The radio pauses ordinary traffic during configuration. Allow extra time at slow settings.
5. Save as stores the form in Profiles.json on this PC. Selecting a profile fills the form. Apply sends it. Use current values discards edits. Read pair refreshes the form from the link.

Both boards boot into Balanced at 915 MHz, SF7, 125 kHz, 4/5, 8 preamble symbols, 28-byte probes, a requested interval of 1 second, normal gain and 0 dBm. Changes live in RAM. If moving the remote to battery power resets it, do that before applying your field profile.

## Controls

Fast uses SF7 at 500 kHz. Balanced uses SF7 at 125 kHz. Medium range uses SF9 at 125 kHz. Long range uses SF10 and 4/6 at 125 kHz. Maximum sensitivity uses SF12 and 4/8 at 125 kHz. Built-in profiles reset both power settings to 0 dBm. Custom profiles save all fields.

Frequency accepts 902.500 to 927.500 MHz in 1 kHz increments for these US JC1 boards. This input range does not establish regulatory approval. Use frequencies, emissions and power permitted for your setup. Leave low data rate optimization on Auto unless deliberately testing it. Auto enables it for symbol durations of at least 16 ms. Boosted receiver gain uses more current. TX is the requested power, not a calibrated measurement.

Test TX mute suppresses outgoing probes, replies and button traffic on that board. Management packets still transmit so you can unmute it remotely. To stop all RF transmissions, power off the board. SW1 toggles the other board's LEDs. SW2 starts or stops local probes. SW3 changes local power. Read pair refreshes settings after a button change.

Range packet size includes protocol fields and a keyed tag. Both directions use the selected size, from 20 to 255 bytes, with padding for the length test. Button frames use 28 bytes. Configuration frames use 40. All use explicit headers and CRC. Airtime is per packet. The firmware allows two packet times plus 300 ms for a reply and schedules probes at least another 50 ms apart beyond that deadline. A change or a fresh test resets range totals. Commands can wait for a long packet exchange to finish.

## Reading results

Teal follows Board 1 TX to Board 2 RX. Orange follows Board 2 TX to Board 1 RX. The transmit panel uses matching colors. Hover for the sample settings and round-trip time. Freeze holds the plot while logging continues. Open CSV reviews a previous run. The controls always address the current USB session. Live log returns to that graph.

The Logs folder holds each CSV and its .events file. The CSV includes RSSI, SNR, TX settings, timeouts, round-trip time and the radio configuration. Frequency and bandwidth are in kHz. Coding rate is 4 divided by coding_denominator. Gain and mute flags use bit 0 for Board 1 and bit 1 for Board 2. Optimization is 0 for automatic, 1 for off and 2 for on. The events file records commands, settings and outcomes. A timeout means the round trip failed. It cannot identify which direction failed.

The yellow warning at -10 dBm gives a 10 dB margin below the receiver operating maximum. At 0 dBm stop testing and separate the boards or reduce the other transmitter's power. A missing packet provides no RSSI. Warnings do not automatically reduce power.

## Reconnect

A proposed change is acknowledged using the old settings. The pair then exchanges test messages using the new settings before committing. A failed trial rolls back. The remote timer can take several seconds or longer at slow settings. If the last acknowledgment is lost, the base checks both profiles. Wait for confirmation and use Read pair.

If one board lost power or the link stays mismatched, select the profile the remote is using. Select Balanced if the remote restarted. Choose Recovery and confirm to retune only the USB board. Select Read pair. Once the link works, apply the desired profile to both boards. Resetting both boards also restores Balanced. No command can reach a remote board that is unpowered or outside radio range.

## Project

Follow the repository quick start to generate the private pairing header before building in STM32CubeIDE 1.18.1. Both boards run LoRaButton/Debug/LoRaButton.elf. The application is in SubGHz_Phy/App/subghz_phy_app.c. The local ST driver has a low data rate optimization override. Keep pair_key.h private and identical when rebuilding both boards. SipHash tags check packet origin and integrity. The link is unencrypted and intended for bench tests, without durable replay protection.
