# Samsung K140 "KEPLER" GNSS core (Exynos 7870): hardware reference

How the GNSS part of the Exynos 7870 works, as far as we know it. The aim is that anyone can write firmware for it from this document alone. Everything was found on one tablet (Galaxy Tab A 10.1 2016 LTE, SM-T585) in three ways:

- **[run]** seen with programs of our own on the core;
- **[rec]** recorded from the vendor's firmware with `trace/`, which logs every hardware access;
- **[read]** concluded from the vendor's program or from the texts it logs, not confirmed by a test.

Statements without a mark are [run] or [rec]. Guesses are called guesses.

## Overview

```
antenna - radio chip S925 -- analog converter -- digital front end -- sample memory -- correlation engine -- Cortex-M0+ -- main processor
          (SPEEDY bus)       0xa0050000          0xa0010000           0xc0000000       0xa0000800            firmware      shared memory, mailbox
                                                 (filters, gain)      (ring + channel records + results)
```

The processor never sees single samples in normal operation. The engine works on its own through a linked list of channel records; the firmware fills them in, reads sums, and runs the control loops. The position is calculated by the main processor.

| Address | Block |
|---|---|
| 0x00000000 | boot ROM, 64 KB |
| 0x00200000 | program and data, 224 KB. The ROM copies the image here from the shared memory. Nobody clears the variables: the image must |
| 0x40570000 | mailbox to the main processor |
| 0x50000000 | shared memory, 4 MB: +0 image, +0x200000 messages out, +0x300000 messages in |
| 0x60000000 | 32 KB memory, stack at the end |
| 0x80000000 | DMA |
| 0x80010000 | clocks |
| 0x80040000 | always on: time, requests, crystal, power |
| 0xa0000800 | correlation engine |
| 0xa0010000 | digital front end |
| 0xa0020000 | SPEEDY bus to the radio chip |
| 0xa0030000 | interrupts of the receiver, baseband clock |
| 0xa0050000 | analog converter and its PLL |
| 0xc0000000 | sample memory, 376 KB: channel records, results, sample rings |

## Antenna

In the SM-T585 the GPS antenna is a small flexible circuit on the inside of the back cover, in the **top right corner** seen from the front, held upright: about 12 mm from the right edge and 9 mm from the top. The Wi-Fi and Bluetooth antenna is beside it, towards the middle; the mobile network's main antenna is in the top left corner. From Samsung's public filing at the FCC (ID [A3LSMT585](https://fccid.io/A3LSMT585): antenna diagram in the SAR report, photos of the inside). In Android's coordinates, from the middle of the screen: x = 65, y = 118, z = -7 mm, which the ROM reports as `GnssAntennaInfo`. Where the phase centre lies and how the reception depends on the direction is not known.

## Processor and start

Cortex-M0+ r0p1 (ARMv6-M: no MPU, no debug unit, Thumb-2 instructions fault), 183 MHz, 32 interrupts. **No signature check.** The first word of the image must be a `bl` to the entry point. The main processor starts it with boot command 1 (0x50000000, length). Boot commands 5 and 6 read and write any word while the ROM waits.

## Mailbox 0x40570000

+0x08 bit 16+n rings at the main processor (2: message, 31: awake); +0x20 clears, +0x24 masks and +0x2c shows interrupts from it (3: confirms that it is awake); +0x80 + 4n words: 10/11 head and tail of the ring out, 12/13 of the ring in.

## Always-on block 0x80040000

Shared with the modem: mistakes here stop the modem or its crystal.

| Offset | Meaning |
|---|---|
| +0x08, +0x0c | time, 32768 Hz. Read it twice until both agree |
| +0x10 | time of the next wake-up (guess) |
| +0x18 | bit 0x80000: **power of the receive path**. Without it everything seems to work, but the converter delivers only its own noise. Bit 0x40000: **keep the crystal on while the modem sleeps**; without it the clock is gone after some 12 s. Bit 0x20000: pulse at the start, the time begins at 0. Bit 0x10000: holds the time while it is written. Bits 0xd800: cleared at the start |
| +0x1c | bit 7: the crystal runs, bit 8: it is starting |
| +0x24, +0x28 | 0x300000, and the low half 0 (0x3ff after a reset), as the vendor sets them |
| +0x2c | requests: bit 0 main processor and shared memory, bit 2 give the shared memory back, bits 3, 4 and 6 the radio chip, which belongs to the modem too (bit 4 clears itself) |
| +0x30 | counter of the crystal |
| +0x38 | events, write to clear: 0x40 answer about the shared memory, 0x80 answer about the radio |
| +0x48 | crystal: 3 on, 0 off |

After a change of the clocks the shared memory is out of reach until the main processor has been woken: set request bit 0, wait 4 ms, clear it, ring 31, wait for interrupt 3.

**Do not ask for the radio chip (request bits 3, 4 and 6).** The vendor's firmware does it at the start. With the very same accesses from our firmware the modem hung at every third or fourth start once it had been up for a minute: its watchdog restarted it 13.5 s later ("modem watchdog reset" in the kernel log), the mobile network was gone for a moment, and with it the crystal. Giving back bit 6 alone is enough to cause it; why the vendor's firmware gets away with it is not known. All registers of the radio chip can be written without the request, and then the modem did not hang in more than 60 starts.

Radio register 0xb4 = 1 means that the GNSS side signs off; the crystal has to go off right after it (`radio_off()`).

## Clocks 0x80010000

+0x10 chip id. +0x38 bit 0 selects the fast clock, then +0x50 |= 0x050361b7 enables the bus clocks. Further bits of +0x50: 0x8, 0x400 digital front end; 0x40000 baseband; 0xa00 interference filters. +0xb4 bits 0-3: reset pulses of parts of the front end. +0x60 = 2 enables the timer below.

## Timer 0x80060000 and sleep

The processor has **no SysTick**. This timer counts with 22.9 MHz and can wake it.

| Offset | Meaning |
|---|---|
| +0x00 | bit 7 runs; bits 0-6: start channel n (clears itself: channels 0-4 when the counter has been taken, 5 and 6 when the alarm comes) |
| +0x04 | write 1 << n: prepare or acknowledge channel n |
| +0x0c | write 1 << n: acknowledge as well. **Without it an alarm goes on for ever** |
| +0x10 | interrupt enable, bit n (5, 6) |
| +0x14 + 4n | the counter taken by channel n |
| +0x28, +0x2c | alarm times of channels 5 and 6 |
| +0x30 | bit n: channel n has taken the counter |
| +0x34 | period, bit 9 of +0x10 enables it (10 ms in the vendor's firmware) |

A nap (`idle()` in `fw/gnss.c`): take the counter with channel 2, acknowledge channel 5 in +0x04 **and +0x0c**, clear interrupt 0 of the processor, write the alarm time, start channel 5, enable its interrupt, `wfi`. Reading the counter after the start disarms the alarm. With masked interrupts a pending one only wakes the processor. Our receiver sleeps 64 to 75 % of the time with 10 to 16 satellites.

## SPEEDY bus 0xa0020000 and the radio chip S925

+0x00 control (0x800000 wakes the chip), +0x04 status (bit 0 done, 1-4 errors, 5 written; write to clear), +0x10 data, +0x14 command: register << 7 | 0x10000 | 0x20000 for writing, +0x20 bit time (35 = 183 MHz / 5.2 MHz) at bit 12 and bit time + 0x30 at bit 22.

| Register | Value of the vendor | Meaning |
|---|---|---|
| 0x48 | reads 0x105 | version, S925 EVT1.1 |
| 0xb4 | 1 | reset, first access after power on |
| 0x00 | 0xffb6c | bits 0x8000 and 0x4000 off: input disconnected, for calibration |
| 0x04, 0x08, 0x0c, 0x50 | 0x1a6190, 0x29a400f, 0x1be93744, 0x14604f8 | oscillator (guess) |
| 0x3c, 0x78, 0x7c, 0x90 | 0x461dcc, 0x3e9008d8, 0x04340000, 0x13c0 | mixer, result of its calibration |
| 0x40 | 0x100400a0 | reads back as 0x114be2a0; 0x100401f0 during calibration |
| 0x68 | 0x28 | 0xa8 during calibration |
| 0x94, 0x98 | 0x40, 0, 8, 0 | state machine: reset, calibrate; 0x98 bit 0 = done |
| 0xa0, 0xa4 | 0x10, 0x30, 0x10, 0 | temperature, result in 0xa4 |

## Analog converter 0xa0050000

PLL: the values are in `analog_pll()` of `fw/front.c`; +0x9c bit 0x200 = locked, then +0x84 |= 0x2000000. Middle voltage: raise bits 4-6 of +0x98 from 0 until both comparators in +0x14 (0x200 and 0x10) have fallen, started by bit 4 of +0x10; results are 2 to 4. +0x40, +0x48, +0x70 to +0x78: spectrum measurement used to calibrate the mixer.

## Digital front end 0xa0010000

| Offset | Meaning |
|---|---|
| +0x00 | enable bits: 1 gain control, 2, 4, 8 GPS, GLONASS, BeiDou, 0x10, 0x100 converter, 0x10000 interference part |
| +0x08, +0x0c | gain control set-up: 0x05141194, 0x36 |
| +0x14 | level: 31 - bits 19-23 = gain. All 0: no clock |
| +0x50, +0x54 | frequency of the first mixer: 0x115584cd, 5 |
| +0x80 | bits 0-2: samples of GPS, GLONASS, BeiDou into the memory (single recordings); bits 6-9 rate of GPS: 1 = 8 samples per chip, 3 = 2 per chip; bits 10-13 GLONASS, bits 14-17 BeiDou. **All three together: 0x1d441** |
| +0x90 + 0x14 n | eight filters against single tones (n = 0-7), 3 words each. The reset value is not neutral: write 0 to let the signal pass |
| +0x130 + 0xc n | start time << 12 and rate: 0x4cc = 8 samples per GPS chip, 0x2b8 = 2; +4: 0x11; +8: counter |
| +0x158, +0x15c + 0x18 n | start and stop time in ticks of 16.369 MHz |
| +0x1cc + 4 n | ring in the sample memory: start / 8 \| size in KB << 16 \| 0x2000000 on |
| +0x1ec + 4 n | write position, KB, from bit 20 |
| +0x1fc | commands of the interference part, 0x10 when idle |

n = 0 GPS, 1 GLONASS, 2 BeiDou.

### Search for interfering tones, and the filters against them

Frequencies are numbers of 24 bits, one is 98.214 MHz / 2^24 = 5.85 Hz: `-(f - 1582677684 Hz) mod 49107000 Hz` in that unit.

- **Search**: six words into +0x204 to +0x218, then command 0x31 into +0x1fc. Done when bit 0 of +0x200 is 0, then command 0x34. The eight strongest lines: +0x220 + 4 n frequency (bits 24 and 25: 0 = subtract the fourth word, 2 = add it), +0x240 + 4 n
  strength (9 bits, shifted left by bits 9-13). Words: length, step?, channel?, distance of the three parts, frequency of the middle, length again. For GPS 0x43, 0xb57f, 0x1fff, 0x556, middle 1575.82 MHz, 0x43; GLONASS 0x43, 0xb57f, 0x17f9, 0x556, 1602.40 MHz, 0x43;
  BeiDou 0x43, 0xb57f, 0x5fe9, 0x556, 1561.50 MHz, 0x43.
- **Filter** n, a loop that follows a tone and subtracts it. Word 0: bits 7-11 and 12-15 speed (15 and 2 at first, 10 and 8 after two seconds), word 1: frequency to start with, `~(2 f)` in 24 bits, word 2: 0xf5f7f. +0x0c of the filter: frequency it is at now,
  +0x10: strength of what it subtracts, 9 bits, bits 9-12: how many powers of two **less** (15: nothing there). Bit n of +0x84 switches it on.
- **Strips**: +0x450 to +0x46c, 256 bits, one for each 8192 Hz around the middle of GPS: set = cut out. Not used by ours.

### Calibration of the mixer (IP2)

A mixer turns strong signals next to GPS (LTE, Wi-Fi) into a disturbance at low frequencies unless its two halves are balanced. Two numbers of 7 bits do that, one for I and one for Q. As an index 0-127 they count from one end to the other; what is written is index - 64 from 64 on and 127 - index below.

1. Gain control off (bit 0 of +0x00 of the digital front end). Converter off (analog +0x20 = 0x1080, +0x00 = 0x20000), its PLL once more with bit 0x1000 of +0x40 set and +0x84 = 0x094ffc90, converter on, middle voltage again, +0x20 = 0x1080.
2. Power of the receive path off (0x80040018 bit 0x80000), so that nothing comes from the antenna.
3. Radio chip: 0x40 bits 4-8 = 0x17, 0x3c = 0x461dcc, 0x90 = 0x10, 0x78 bit 1 on, 0x7c = 0x08360000. It then makes a test signal itself.
4. One measurement: analog +0x40 = 0x18f0, 1 us, +0x48 = 0x50000000 | Q << 7 | I, +0x40 = 0x19f0, 1 us, wait for bit 8 of +0x70. Results: bits 5-24 of +0x74 and of +0x78. The smaller the sum of their squares, the better.
5. Search: Q in steps of 8 with I at index 64, I in steps of 8, then Q and I in steps of 1 up to 16 around what was found.
6. Radio chip: 0x90 = Q << 13 | I << 6, 0x78 bit 1 off, 0x7c = 0x04340000. Power of the receive path on, converter and PLL as before (+0x84 = 0x114ffc90, bit 0x1000 of +0x40 off).

### Rings for all three systems

`samples_all()` in `fw/front.c`. Order: 0x80 = 1, 0x41, rate of GPS, 0x1441, 0x1d441, then bit 0x4000 of +0x00, then for each system ring and start time. GPS and GLONASS need 4 KB per ms (8.18 MHz, 2 + 2 bits), BeiDou 2 KB. The vendor uses 10 ms for each, we 20 ms.

**The start time** (+0x158) belongs to a counter with 16.369 MHz that runs from the start of the clocks. A time that is over never comes again: the rings stay empty, everything else looks normal. The counter: channel 5 of 0xa0030000, set up with 8 in bits 20-23 of +0x0c, then write 0x20 to +0x14, clear bit 5 of +0x24, write 0x20 to +0x00, wait until bit 5 of +0x04 is 0; the value is in +0x40. (+0x138 of the digital front end is not that counter; we took it for one until 0.4, and the start only worked because it always took equally long.)

**Bit 0x4000 of +0x00 makes the rings endless.** Without it they stop when the counter of 32 bits (16.369 MHz) reaches the stop time, after 262 s at the latest, and all channels report frozen values.

## Correlation engine 0xa0000800

| Offset | Meaning |
|---|---|
| +0x00 | control: bits 0 and 1 run the two stages (called SS2 and SS3 in the vendor's texts), 0x400 set at the start |
| +0x04, +0x08 | first record of each stage (offset in the sample memory / 8, guess), 0 = at 0xc0000000 |
| +0x0c | record being worked on: low half stage 1, high half stage 2, address / 8 |
| +0x50 | bit 0, set once; +0xc0 = 0xf3f52d77 before |

Stage 1 correlates samples with the code and adds up coherently; stage 2 transforms (FFT) and adds up the energy [read].

### How it works, in short

The engine walks through a linked list of channel records for ever. For each running record it takes the next 7 ms of samples (word 0x20), multiplies them with carrier and code, adds up, and writes the time of the next piece into the record.

- **All systems use the same grid:** positions are 1 / 1.023 MHz apart (one "CHIP": 2048 units of 1/128 tick), whatever the real chip length is: one GPS chip, half a GLONASS chip, two BeiDou chips. Each position has 4 places 244 ns apart.
- **It keeps its pace but never catches up.** It comes to a record every 7 ms and works on 7 ms. A delay, for example from many searches at once, stays for ever, and when it gets longer than the ring of samples, sums are lost (flag 0x40) and after that everything may stand still for 0.1 s. Remedy: write 8 instead of 6 into word 0x20 after an update that came more than 3 ms late, then 6 again: the step is 9 ms once, and the delay shrinks. This took us from 1300 restarts of channels in two minutes to 4.
- Transforms cost much: with 0x145 in word 0x88 (320 points at 40 places) ten channels were too many.

### Channel record, 256 bytes each from 0xc0000000

Addresses inside the sample memory are given divided by 8. "Vendor": values of the vendor's firmware.

| Offset | Meaning |
|---|---|
| 0x00 | bits 0-14 next record; then the system: GPS 0x00100000, GLONASS 0xc0528000 \| (channel + 7) << 26, BeiDou 0x00370000; bit 24 set for tracking. (Bits 15-16 are the kind of code: 0 GPS, 1 GLONASS, 2 BeiDou; 3 does nothing) |
| 0x04 | mode: tracking 0xc248800f (BeiDou 0xc248880c), wide search 0x04888009, narrow search 0x0c88800f. Bits 12-15: samples per chip (8); with other values the places lose their spacing |
| 0x08, 0x0c | buffers: header, sums, energies, peaks (see `fw/corr.c`) |
| 0x10, 0x14 | flags, software's and engine's half. A flag is raised when both halves differ. Bits 0 and 17 of 0x10 with bits 0, 1, 16, 17 of 0x14 hand the record over. 0x40 samples overwritten before use, 0x80 sum too large, 0x80000 finished, 0x800000 transform overflow, 0x8000000 scaling error |
| 0x20 | low part: ms per step - 1 (6). Upper half: only in searches, unknown |
| 0x28 | bits 0-9 1023; bits 16-25 **number of positions - 1**; bits 30-31 GLONASS: lowest bits of the channel's frequency |
| 0x2c | GPS: 0x3ff \| start of G2 << 16 (first ten chips, mirrored). The start is free, so the hardware can make all C/A codes, also those of QZSS and SBAS. BeiDou: 0x2aa \| first eleven chips of its shifted G2 << 16, first chip in bit 0. GLONASS: frequency of the channel: -(395656.25 + 562500 k) Hz as a phase of 34 bits per sample of 8.1845 MHz, upper 32 bits here |
| 0x30 | bits 0-9 number of places - 1; bits 16-20 **ms per sum - 1**; bits 24-25 mixing: **3 keeps the 4 places of a position apart**; with 0 their pairs change places every 2 ms, with 1 and 2 more often, so that they are blurred in longer sums (the vendor does that for GPS); bits 28-29 0 tracking, 1 wide, 2 narrow search |
| 0x34 | bits 4-6: scale 1 / (1 + n / 8). Bits 25 and 27 are set by the vendor for BeiDou and GLONASS; they do **not** remove the second code |
| 0x38 | time at which the next code period begins, 1/128 tick; written by the engine after every step |
| 0x40 | carrier frequency, unit 16.369 MHz / 2^35 |
| 0x44 | low half: change of the frequency, 0.45 Hz/s per unit. Keep 0 |
| 0x60 | GLONASS: 0x88442211 |
| 0x88 | bits 4-8 sums per transform; bits 0-2 v: transform of sums x 2^(v-1) points |
| 0x8c | sums per transform << 16 \| their size in units of 8 bytes |
| 0x9c | number of transforms << 22 \| (frequencies - 1) << 16 |
| 0xb0-0xbc | counters |

Header of a buffer of sums (0x68 bytes): +0x34 address of the sums twice, +0x3c the write position in the low half, +0x40 (entries - 1) << 12 | units of 8 bytes per entry, +0x44 units in total.

### Changing frequency and code of a running channel

Write 0x38 and 0x40 within about 1.5 ms after the engine has written 0x38, later it may undo the change. So: read 0x38 often, and always believe what the record says. A stopped record gets its old state written back after a moment: let it rest for 50 ms and use another one meanwhile.

The code follows the carrier by itself, but its clock is slightly off. Add this to 0x38 for each ms: GPS 546/1024 unit, GLONASS 2/1024, BeiDou 551/1024. The carrier word belongs to a frequency 5.5, 5.8 and 4.5 Hz lower than the nominal intermediate frequencies 96250, 96244 and 95375 Hz. Measured with `sdr/rates.py` over all satellites, the same for each of them within 0.2 m/s.

### Tracking

`corr_track()`: sums of 1 ms at 40 places, ring of 23 entries. An entry has 40 pairs of signed bytes (I, Q) and 8 bytes more. Place n belongs to a replica that begins n x 244 ns after the start of the record. Early and late half a chip apart: 2 places for GPS, 4 for GLONASS, 1 for BeiDou. The noise of two places correlates with 0.75, 0.5, 0.25 for a distance of 1, 2, 3 places (`sdr/scan.py` checks a setting with noise alone, no satellite needed).

**The second codes have to be removed by software**, in the sums of 1 ms: GLONASS changes the sign after 10 ms of each symbol, BeiDou multiplies with 00000100110101001110. Checked with a GPS satellite in a BeiDou record: its data bits come through unchanged.

### Wide search

`corr_wide()`: 512 positions, 2 values for each, 5 frequencies 143 Hz apart, sums of 7 ms. The table holds **first the values half a CHIP earlier, then those at whole CHIPs**: place = 5 x (512 x half + position) + frequency, frequencies in the order 0, -2, +2, -1, +1. (We first took the first half for garbage and missed every second satellite.) Peak table: 8 words, energy in the low half, place in the high half, the largest last. Positions 1014 and 1015 are high at times: not a signal.

### Narrow search

`corr_narrow()`, for satellites whose time is known: 8 positions x 4 places, 20 ms in phase, so it has to start with a data bit. Table of bytes, one row per place: rows 0-7 the first place of the 8 positions, 8-15 the second and so on. Columns are the frequencies in steps of 6.25 Hz (sums x 8 points in the transform), in the order 0, -8, 8, 9, -7, 1, -1, 7, -9, -6, 2, -2, 6, -5, 3, -3, 5, -4, 4. Each search has its own scale: compare with the mean of its own table. Finds GPS down to about 13 dB-Hz in 5 s.

For GLONASS and BeiDou it sees the signal through the second code: half of the energy at +-37 Hz, and 7 % at +-31 Hz. Good enough for a first look; `fw/look.c` does the real search by software from sums of 1 ms.

## Raw samples

The vendor's firmware can stream the samples of the radio ("SOFTI"): 1 KB blocks from the sample memory at 0xc0000000 into a ring of 1 MB at 0x50100000. Message 0x8b starts it (u16 size 16, u16 0, u32 blocks for GPS, GLONASS, BeiDou, u32 0), but it is marked as internal in the message table (word at 0x27d28 of the image).

- GPS: 8 x 1.0230625 MHz, 4.09 MB/s. One byte holds two samples, low half first. Bits 0-1 are I, bits 2-3 Q, each magnitude (1 or 3) and sign.
- The core's clock is 16.369 MHz, 61 ppm above 16 x 1.023 MHz. So the signal lies at 96250 Hz, and the C/A code drifts by half a sample per millisecond.
- Frequency = 96250 Hz + clock error - Doppler. So the spectrum is mirrored: an approaching satellite is lower.
- A block of 1 KB begins at a multiple of 2048 ticks of the core's clock. The correlation engine and the raw samples agree within 1 to 2 ticks (`sdr/late.py`, four GPS satellites: -1.1 to -1.6 ticks of 16.369 MHz).

**Raw samples while the receiver works** (`fw/raw.c`, since 0.6): our firmware does the same next to its normal work. The host clears +0xff000 of the shared memory, sends message 0x55 (u16 at +4: number of blocks), and takes the blocks out of the ring of 1 MB (a quarter of a second) at +0x100000. At +0xff000: `GRAW`, blocks written, most blocks that the core was behind, blocks lost, then u64 the time (units of 1/128 tick) when the first block was seen to begin. Copying 1.2 s every 5 s with 24 channels: at most 26 blocks of 80 behind, none lost.

**Without an end** (since 0.7): the longer message 0x55 has the number of blocks as u32 at +8; 0xffffffff goes on until a message with 0 there. The host reads the ring of 1 MB at least four times per second. In long runs the core was up to 74 of its 80 blocks behind, so sooner or later it misses a whole turn of 20 ms, and nothing in the write position shows that. The firmware compares the number of blocks with the clock (one block is 4096 ticks) and leaves out the numbers of the lost ones, so that the time of all later blocks stays right; +0xff020 counts the turns lost. 4.09 MB/s; reading them takes 4 % of one Cortex-A53 at 1.6 GHz.

### Phase of the carrier and gain

(since 0.7, `fw/chan.c`) The frequency loop alone leaves 0.14 to 0.27 m/s of noise, and up to 0.25 m/s of steady error with weak signals. The phase is better, and the engine does not hand it out. So the firmware adds up what the oscillator of each record turns (time between two steps * frequency word / 1024, in 2^-32 turns) and follows the rest in the sums of 20 ms with a loop of 3 Hz on twice the angle, which does not know the sign of the symbols. Half a turn stays unknown. Things that went wrong on the way:

- the times of the records only resolve 0.14 m, so the phase cannot be had from them;
- every 25 Hz the sums of 20 ms look the same. A loop that begins before the frequency has settled holds on a wrong line just as well: GPS was 50 Hz off;
- a record that is started again starts its oscillator from 0. That has to count as a slip.

Checked with satellites and a tablet at rest: the difference between two satellites lies within 0.7 to 1.5 cm of a smooth curve over 20 to 33 s, and the changes per second fit the orbits within 0.02 to 0.05 m/s, including the wandering of the crystal.

The gain (digital front end +0x14, 31 - bits 19-23) is 18 or 19 here. How many dB a step has was not measured.

### When the engine stops

On 27 December 2026 the engine stopped as a whole after 30 s with 12 channels: the times in all records stood still, and new records did not help (5274 of them in 45 s). Why, and how often it happens, is not known. Before 0.7 the firmware then sent the last measurements again and again, with times calculated forward, and the position drifted away with 10 m/s. Now `chan_watch()` starts the engine from nothing if no record has moved for 0.2 s. Tested by linking the first record to itself (`DEFS=-DSTALL=1`, every 40 s): 10 and 19 channels went on within a second.

### Galileo

- **The correlation engine cannot do it.** Kind of code 3 (bits 15-16 of word 0x00) is skipped: in six variants the time of the record never advanced and no sums appeared (`fw/kind.c`). `fw/kind.c` with `sdr/kind.py` also recovers the code that the engine makes, by correlating it with itself: 995 of 1023 chips of GPS 1. The period of a code at frequency 0 is 16368 ticks for all kinds. There are no Galileo codes in the vendor's firmware, although its texts mention the system: they would need 4 KB per satellite, because they are random numbers and not made by a shift register.
- **The radio receives it.** E1 has the same frequency as GPS L1 and passes the same filter. `sdr/galileo.py` finds satellites without knowing anything: E10, E11, E18 and E25 within 1.4 chips of the place that their orbits predict.
- So the main processor does the correlation, from raw samples: `src/gal.c` in [open-exynos-gnss](https://github.com/ElDavoo/open-exynos-gnss). Knowing position and time from the other satellites, it only has to look at one place, and can add up 100 ms in phase with the pilot signal E1-C. That finds satellites at 12 dB-Hz.

`sdr/find.py` finds satellites in such a recording with public codes only. First success on 2026-12-24: G10 with 13.8 sigma in 240 ms indoors, 1750 Hz measured, 1884 Hz predicted from public orbits. The vendor's search reported the same satellite with 30 dB-Hz at that moment.

## Start-up in the right order

1. Always-on block as in the table above (0x18, 0x24, 0x28), request the main processor, crystal on, wait 5 ms, open SPEEDY. Not the request for the radio chip.
2. Fast clock and bus clocks; 30 ms; baseband clock 0xa0030098 |= 0x500.
3. Power of the receive path (0x80040018 bit 0x80000).
4. PLL of the converter, reset of the front end, radio registers, converter on, middle voltage, mixer values.
5. Clock 0x40000, GPS/GLONASS/BeiDou parts, gain control. After some 100 ms the level settles.
6. Interference part: clock bits 0xa00, all eight filters to 0.
7. Rings of all three systems. 0xa003009c = 0x17ffe002, then the engine.

`fw/radio.c` does 1 and 2, `fw/front.c` the rest.

## False signals outdoors

With strong satellites in view the wide search also finds their cross-correlations: another satellite's code seems to be there, about 24 dB below the strong signal, at a wrong place of the code and with the Doppler of the strong one plus or minus a multiple of 1 kHz. Such a signal can be followed like a real one, and as long as it is, the right satellite is not searched for. We saw it in about half of the outdoor starts (G21, really 40 dB-Hz, held at the wrong frequency for 25 s). The remedy: as soon as the clock error is known from the strongest satellite, a much weaker channel more than 500 Hz from its predicted frequency is dropped and searched again at once.

Reflections: early and late at a half and a quarter of a chip together ("double delta", 2 (L1 - E1) - (L2 - E2)) make the code loop less sensitive to them. All the places needed are in the entry anyway. It costs noise, so it is only used above about 27 dB-Hz.

The memory has room for 24 channels, and the engine keeps up with them: 8 to 13 ms behind, with the samples staying for 20 ms.

## Strong signals

The engine delivers sums of 1 ms with 8 bits. Word 0x34 of a tracking record (bits 4 to 6) is their scale. Measured on the noise: 0x40, the vendor's value, 28 to 30 steps; 0x70, 21 steps. More bits (0x71, 0x78, 0xf0, 0x170) change nothing, so
21 is the smallest. A signal alone reaches the end at 40 dB-Hz with 0x40 and at 42.6 dB-Hz with 0x70. Open sky gives 45 to 50.

What is cut off can be had back: half a chip beside the middle there is half of the signal, so both sides together are as large as the middle, and each of them has room for 6 dB more. `read_sums()` in `fw/chan.c` takes that sum where the middle
is at the end.

| C/N0, simulated (`sdr/clip.py`) | 0x40 | 0x70 | 0x70 and the sides |
|---|---|---|---|
| 40 | 39.5 | 39.9 | 40.0 |
| 44 | 41.4 | 43.2 | 44.1 |
| 48 | 42.0 | 44.4 | 47.8 |
| 50 | 42.2 | 44.6 | 49.2 |

At a window no signal is that strong, so it was tested on the chip with an earlier end (20 instead of 127, `-DLIMIT=20`, two rounds in turns, mean of 7 satellites): 21.1 dB-Hz without the sides, 27.5 with them, 26.5 without the early end.
**Not tested**: real signals above 42 dB-Hz, under open sky.

## Not known or not done yet

- The upper half of word 0x20, words 0xc8, 0xd8 to 0xec.
