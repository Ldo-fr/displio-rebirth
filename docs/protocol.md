# Displio V1.0 — USB HID bootloader protocol

Reverse-engineered from the device over USB (box closed). Status flags:
**[confirmed]** tested and reproducible, **[tentative]** inferred, not fully verified.

## Device

| Item | Value |
|---|---|
| USB ID | `0483:a197`, manufacturer `DISPLIO`, product `DISPLIO V1.0` |
| Speed | Full speed (12 Mbit/s), bus powered + self powered |
| Interface | 1 × HID, vendor usage page `0xFF00` |
| Endpoints | `0x81` IN / `0x01` OUT, interrupt, 64 bytes, `bInterval` 32 |
| Reports | 64-byte input + 64-byte output, **no report ID** |
| MCU | STM32 (vendor ID 0483), 128 KiB flash at `0x08000000` **[tentative]** |

On Linux the device shows up as `/dev/hidrawN`; writes must be prefixed by a
`0x00` report-ID byte (65 bytes written, 64 sent on the wire).

## Flash map

| Range | Content | Access |
|---|---|---|
| `0x08000000`–`0x08003FFF` (16 KiB) | Bootloader | read/write refused (error `0x04`) **[confirmed]** |
| `0x08004000`–`0x0801FFFF` (112 KiB) | Application | read/write/erase **[confirmed]** |
| `≥ 0x08020000` | — | refused (error `0x03`) **[confirmed]** |

## Packet format (both directions) **[confirmed]**

| Bytes | Field | Notes |
|---|---|---|
| 0 | seq/dir | host → device: `(seq << 1) \| 1`; device → host: even value |
| 1 | command / status | |
| 2–61 | payload | zero padded |
| 62–63 | CRC | CRC-16/EN-13757 over bytes 0–61, little-endian |

CRC-16/EN-13757: poly `0x3D65`, init `0x0000`, no reflection, xorout `0xFFFF`.

```python
def crc16_en13757(data):
    crc = 0
    for b in data:
        crc ^= b << 8
        for _ in range(8):
            crc = ((crc << 1) ^ 0x3D65) & 0xFFFF if crc & 0x8000 else (crc << 1) & 0xFFFF
    return crc ^ 0xFFFF
```

A request with a bad CRC gets the reply `xx 09 0a 00…`.

### Sequence numbers **[partially understood]**

* `SYNC` (`0x01`) sent with byte 0 = `0x01` always succeeds and resets the counter.
* After `SYNC`, streaming commands (`READ`, `WRITE`) are accepted with byte 0 =
  `0x01, 0x03, 0x05, …` (seq 0, 1, 2, …). Tested over > 2 000 consecutive packets.
* Re-sending the same byte 0 as the previous packet seems to return the previous
  reply again (retransmission) **[tentative]**.
* Wrong sequence → error `0x01`.

The host tool always sends `SYNC` before each logical operation.

## Commands

| Cmd | Name | Request payload | Reply |
|---|---|---|---|
| `0x01` | SYNC | — | `00 02 00…` **[confirmed]** |
| `0x02` | GET_INFO | — | `xx 01 00 01 01 SS SS SS SS` — `01 01` = bootloader version 1.1 **[tentative]**; `SS` = `ffffffff` after erase, `ffff0000` after any write **[observed]** |
| `0x03` | ERASE_APP | — | `xx 02 00…` after ~2.5 s; erases the whole 112 KiB application area **[confirmed]** |
| `0x04` | WRITE | `N:u8 (1..13)`, `addr:u32le`, `N × u32` | `xx 02 00…` **[confirmed]** |
| `0x05` | READ | `N:u8 (1..13)`, `addr:u32le` | `xx 05 N addr:u32le data[N×4]` **[confirmed]** |
| `0x06` | VALIDATE | — (payload ignored) | `xx 02 00…` if the image CRC is valid, else error `0x05` **[confirmed]** |
| `0x07` | START_APP | — | no reply; after a successful `0x06` the bootloader jumps to the application and USB disappears **[confirmed]** |
| `0x08` | ? | — | device re-enumerates (stays in bootloader) **[observed]** |
| other | — | — | error `0x08` |

### Application image format **[confirmed]**

* Vector table at `0x08004000` (initial SP, reset handler, …).
* The last word of the area, `0x0801FFFC`, holds the **STM32 hardware CRC-32**
  (poly `0x04C11DB7`, init `0xFFFFFFFF`, 32-bit little-endian words, no reflection,
  no final xor) computed over `0x08004000..0x0801FFFB`, unused bytes = `0xFF`.
* `0x06` checks that CRC; `0x07` then starts the application.

Throughput: about 25 KiB/s for reads (52 bytes per round-trip).

## Stock application: software entry into the bootloader **[observed]**

The stock application enumerates with the same USB ID and strings as the
bootloader (`0483:a197`, `DISPLIO V1.0`) and speaks the same packet format, but
it does not implement the bootloader commands:

| Request | Reply from the stock application |
|---|---|
| `SYNC` (`0x01`), `GET_INFO` (`0x02`), `READ` (`0x05`) | `xx 0c 00…` (status `0x0c`, empty payload) |
| `0x0b` (no payload) | none — the device resets and re-enumerates in bootloader mode after ~7 s |

This gives a button-free way into the bootloader for the first flash, used by
`displio_tool.py enter-bootloader`: `SYNC`, check for status `0x0c`, send `0x0b`,
wait for the device to come back, confirm with `GET_INFO`. Observed on one unit
whose button-hold entry kept booting the stock firmware.

The three firmwares can also be told apart by `bcdDevice` in the USB device
descriptor: `0.01` = bootloader, `1.00` = stock application, `2.00` =
displio-rebirth (which additionally reports the product string `DISPLIO REBIRTH`).

## Error replies (`xx 04 CC…`)

| Code | Meaning |
|---|---|
| `0x01` | sequence error |
| `0x02` | invalid word count (must be 1..13) |
| `0x03` | address ≥ `0x08020000` |
| `0x04` | address < `0x08004000` (bootloader protected) |
| `0x05` | application verification failed (`0x06`) |
| `0x08` | unknown command |

## Open questions

1. ~~Parameters expected by `0x06`~~ — solved: CRC-32 at `0x0801FFFC`.
2. ~~Does the bootloader jump automatically?~~ — after `0x06` + `0x07` it does,
   and it presumably does so at every reset while the CRC is valid.
3. ~~What brings the device back into the bootloader once an application runs~~ —
   solved: a non-zero `BKP_DR1` followed by a reset (see
   [hardware.md](hardware.md#bootloader--recovery-mechanism)). The stock firmware
   exposes this as USB command `0x0b`, see below.
4. Exact STM32 part number, clock and pin mapping (display, accelerometer, Wi-Fi,
   buzzer, battery).

