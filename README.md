# Open source GNSS firmware for the Samsung Exynos 7870 (K140 "KEPLER" core)

A free replacement, written from scratch, for the closed firmware of the GPS receiver in the **Exynos 7870** (the Cortex-M0+ core that Samsung's texts call **K140** or **KEPLER**, with the radio chip S925). It receives **GPS, GLONASS and BeiDou** and works with the open host software [open-exynos-gnss](https://github.com/ElDavoo/open-exynos-gnss), so that nothing of Samsung's or SiRF's is needed for GPS on mainline Linux, postmarketOS or LineageOS. Developed on the **Samsung Galaxy Tab A 10.1 2016 LTE (SM-T585, gtaxllte)**.

21 KB instead of 169 KB. No vendor code inside.

## State

Works in daily use tests on one tablet, in Android 17 (LineageOS 24) on Linux 7.3:

| | |
|---|---|
| Systems | GPS L1 C/A; GLONASS L1OF (all 14 channels); BeiDou B1I, also C38 to C46, which the vendor's firmware does not know; Galileo E1 together with the host software |
| Satellites | up to 24 at once |
| First position | 10 to 30 s at a window with known orbits |
| Accuracy | the vendor's firmware is still a little better: median error 12 m (11 recordings, 4 to 37 m) against **14 m with ours** (14 recordings, 5 to 68 m), at two windows and outdoors, all calculated with the same version of the library. With good signals both measure equally well (spread about 5 m); ours has more outliers in the first seconds. *Until 26 December this line said "as good as the vendor's": that was wrong, a fault of our library made the vendor's positions worse* |
| Satellites at that window | 14 to 16 with ours, 8 to 14 with the vendor's (version 0.2 with 16 channels) |
| Outdoors, half of the sky blocked, not moving, 4 runs of a minute each in turn | satellites used: 18 to 21 with ours, 16 to 18 with the vendor's. First position: 9 to 12 s against 8 to 9 s. Scatter around the mean (median): 3 to 9 m against 2 to 5 m, so **the vendor's positions are steadier** (measured with the same fault of the library, so the vendor's may be better still). The means of single runs differ by up to about 20 m with both |
| After deep sleep | 3 of 3, position after 17 to 20 s |
| Processor | asleep 64 to 75 % of the time |
| Battery, whole tablet, 6 turns each | receiver off 186 mA, with ours 209, with the vendor's 207: no difference that can be measured |

Since 0.5 the mixer of the radio chip is calibrated at each start (0.1 s): what is left of the test signal is 2 to 6 times less than with the fixed values we had before, on this tablet with the same reception. And the start no longer depends on how long it takes: before, a start that was 40 ms slower received nothing at all.

Better than the original: sums of 1 ms with a correlator in steps of 1/4 chip for all systems, more BeiDou satellites, start without knowing the time.

**Not tested or not there yet:**

- tested on one device only, mostly indoors at a window, half an hour outside, and not while moving;
- the filters against single interfering tones are on since 0.6 (searched every 10 s; `DEFS=-DTONES_ON=0` switches them off). On this tablet one follows the tablet's own tone at 1560 MHz, 60 times its 26 MHz crystal. In four rounds in turns with 10 to 20 satellites in view it did no harm, and a gain cannot be told from chance: 9 to 11 satellites used with the search, 6 to 10 without;
- strong signals (over 40 dB-Hz) may be cut in the 8 bit sums; the measured strength is too low then;
- QZSS (since 0.4) was never received: no such satellite can be seen from Europe. Its signal is that of GPS with other codes;
- **Galileo** works together with the [host software](https://github.com/ElDavoo/open-exynos-gnss): the correlation engine cannot make its codes, so the firmware hands over a second of raw samples every few seconds while it goes on with everything else, and the main processor does the rest;
- since 0.7 the raw samples can also go on without an end next to the normal work. With them the host software reads Galileo's messages and checks their **signature (OSNMA)**, and forged satellites are left out;
- since 0.7 the phase of the carrier (GPS, GLONASS, BeiDou; within 0.7 to 1.5 cm between two satellites, half a wavelength uncertain) and the gain of the receiver;
- since 0.7 the correlation engine is started again if it stops. Seen once, 30 s after a start: before, the receiver sent old values from then on, and the position drifted away. **Please update**;
- **SBAS** (EGNOS, WAAS, MSAS, GAGAN, ...) is done like Galileo by the [host software](https://github.com/ElDavoo/open-exynos-gnss#sbas-egnos-waas-msas-gagan-) from the raw samples: the engine could make the codes, but its sums over 7 or 20 ms do not fit symbols of 2 ms. Tested with recordings of others, **no real one was received on the tablet yet**: two approaches found nothing, all 19 codes in 3 s of samples without knowing anything (`sdr/sbas.py`: at most 5.4 sigma, which is noise; two GPS satellites in the same recording had 11 and 7), and 10 s with the clock error known from GPS, only +-250 Hz around the right frequency and in steps of the 2 ms symbols (at most 4.9 sigma; EGNOS 123 and 136: 4.5 and 4.1). The satellites stand in the south, and nothing of them arrived where the tablet was;
- between positions that are wanted 10 s apart or more Android switches the receiver off (since the library no longer claims to do that itself).

## Devices with this chip

The Exynos 7870 (`universal7870`) is in the Samsung Galaxy Tab A 10.1 2016 (SM-T580, **SM-T585**), J7 2016 (SM-J710), J7 Prime (SM-G610), A3 2017 (SM-A320), J5 2017 (SM-J530), J7 2017 / J7 Pro (SM-J730), J7 Nxt / Core (SM-J701), J6 (SM-J600), A6 2018 (SM-A600) and M10 (SM-M105). **Only the SM-T585 was tested.** The others should have the same GNSS core, if they do not use a separate GPS chip (as the SM-T580 does, from Broadcom). Reports are welcome.

## Build and use

```sh
NDK=/path/to/android-ndk ./build.sh       # or without NDK if clang and lld are in PATH
```

Put `out/open-gnss-k140.bin` into `/vendor/firmware/` (or `/lib/firmware/`); the library and the program `kgnss` of open-exynos-gnss use it. The kernel driver for `/dev/gnss_ipc` and the modem driver are in [this pull request](https://github.com/alessandro-fontana/linux-exynos7870/pull/2); the modem has to run, because the crystal is shared.

The firmware is loaded into the core's memory at each start. Nothing is written permanently, and the core accepts any image: there is no signature check.

## How it works

| File | |
|---|---|
| `fw/radio.c`, `fw/front.c` | power, radio chip, converter, sample rings |
| `fw/corr.c`, `fw/sig.c` | channel records of the correlation engine; the signals of the three systems |
| `fw/chan.c` | follows satellites: loops for code and frequency, data bits |
| `fw/seek.c`, `fw/look.c` | searches: wide without knowing the time, then narrow ones with 20 ms in phase |
| `fw/when.c` | the time from the data bits, predictions of the main processor, navigation data |
| `fw/gnss.c` | messages and sleep |

[`HARDWARE.md`](HARDWARE.md) describes the hardware, for which there is no public documentation: enough to write another firmware. The messages are in `PROTOCOL.md` of open-exynos-gnss. `research/`, `trace/` and `sdr/` hold the programs with which it was found out: own test programs on the core, a recorder that logs all hardware accesses of an image, an emulator for the start-up, evaluation in Python.

## Security

What comes from outside: data bits of the satellites (radio) and lists from the main processor (host). `test/fuzz.sh` runs the code for both on a PC with random and changed input under address and arithmetic checks (clang, libFuzzer). On 26 December that found one fault: an uncertainty of the time from the host was not limited, so that a senseless value would have made one search take almost forever; it is capped now. After that 1.1 million inputs found nothing more. Not covered: the code that touches registers, which only runs on the core, and the start messages of the host for the radio.

The core has no secrets, but it knows the position's raw data: whoever may open `/dev/gnss_ipc` can calculate where the device is. In Android only the GNSS service may.

## See also

- [open-exynos-gnss](https://github.com/ElDavoo/open-exynos-gnss): the host software, replaces Samsung's `gpsd` and `gps.default.so`
- [open-exynos-mfc](https://github.com/ElDavoo/open-exynos-mfc): open firmware for the video codec of the same chip (`s5p-mfc-v10.fw`)
- [open-qca9377-firmware](https://github.com/ElDavoo/open-qca9377-firmware): open firmware for the Wi-Fi chip of the same tablet (Qualcomm QCA9377, ath10k)

## Licence

MIT. The vendor's firmware, dumps of the boot ROM and recordings are not included.

This is interoperability work, not connected to Samsung. It was written with the help of an LLM (Claude).
