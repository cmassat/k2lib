#!/usr/bin/env python3
"""smf2blob.py -- convert a Standard MIDI File into a frame-quantized
event blob for the F256's SAM2695 MIDI player.

The SAM2695 is a raw GM synth: it plays the MIDI bytes written to it, in
real time. It does not parse SMF files, so the SMF must be parsed and
scheduled on the PC side, once, and the result embedded in the demo PGZ
(no SD dependency for music). This script does that conversion. See
docs/sam2695.md for the hardware side.

Blob format (integers little-endian unless noted):

    Offset  Size  Field
    0       4     magic "SMID"
    4       1     version (1)
    5       2     total frames at 60 Hz (u16; song must be < 1092 s)
    7       ...   groups follow

    Each group:
        u8    gap     frames to skip before this group (0-254);
                      255 = escape, next 2 bytes are the gap (u16)
        u16   count   number of MIDI bytes in this group
        ...   bytes   raw MIDI, in order

    The player emits a group's bytes in the frame its gap lands on.
    Frames with no events simply have no group. Event order inside a
    frame is the SMF's own (merged across tracks, stable by
    track-then-file order), which is note-off-before-note-on by
    convention.

What is kept and what is dropped:
    kept    channel messages (note on/off, PC, CC, pitch bend, ...)
            sysex (F0h/F7h), passed through whole, quantized to the
            frame it starts in
    dropped meta events, except FF 51 (tempo), which is applied to
            the tick->time map and then discarded -- the SAM2695 is
            a synth, it gets no tempo meta. System common messages
            other than sysex (MTC, song position, ...) are dropped.

SMPTE timing (division >= 0x8000) is rejected: nothing on this board
needs it and no known fixture uses it.

Usage:
    smf2blob.py input.mid [-o output.blob] [--fps 60] [-v]

-v prints a per-track and per-message-type breakdown.
"""

import argparse
import struct
import sys
from bisect import bisect_right

FPS_DEFAULT = 60
GAP_ESCAPE = 255
GAP_MAX = 65534  # escape gap is u16
BLOB_MAGIC = b"SMID"
BLOB_VERSION = 1

# Channel message payload lengths, keyed by high nibble.
CH_LEN = {0x80: 2, 0x90: 2, 0xA0: 2, 0xB0: 2, 0xC0: 1, 0xD0: 1, 0xE0: 2}
CH_NAME = {0x80: "note_off", 0x90: "note_on", 0xA0: "aftertouch",
           0xB0: "cc", 0xC0: "program", 0xD0: "channel_press",
           0xE0: "pitch_bend"}


class SmfError(Exception):
    pass


def parse_vlq(data, pos):
    """Variable-length quantity. Returns (value, new_pos)."""
    value = 0
    while True:
        if pos >= len(data):
            raise SmfError("file ends inside a VLQ")
        b = data[pos]
        pos += 1
        value = (value << 7) | (b & 0x7F)
        if not b & 0x80:
            return value, pos


def parse_smf(data):
    """Parse the whole file. Returns (fmt, division, tracks, tempos).

    tracks is a list (per track) of (abs_tick, event_bytes); event_bytes
    includes the status byte. tempos is a list of (tick, us_per_quarter)
    in file order (conductor tracks first in practice, but sorted later).
    """
    if data[:4] != b"MThd":
        raise SmfError("not an SMF (no MThd)")
    hlen = int.from_bytes(data[4:8], "big")
    if hlen < 6:
        raise SmfError(f"MThd length {hlen} too small")
    fmt, ntrks, division = struct.unpack_from(">HHH", data, 8)
    if division & 0x8000:
        raise SmfError("SMPTE timing not supported")
    if fmt not in (0, 1, 2):
        raise SmfError(f"unsupported SMF format {fmt}")

    pos = 8 + hlen
    tracks = []
    tempos = []
    for t in range(ntrks):
        if data[pos:pos + 4] != b"MTrk":
            raise SmfError(f"track {t}: no MTrk at {pos}")
        tlen = int.from_bytes(data[pos + 4:pos + 8], "big")
        pos += 8
        end = min(pos + tlen, len(data))
        tick = 0
        last_status = None
        events = []
        while pos < end:
            delta, pos = parse_vlq(data, pos)
            tick += delta
            b = data[pos]
            if b & 0x80:
                status = b
                pos += 1
            else:
                # Running status. SMF encoders rarely use it, but the
                # format allows a bare data byte to inherit the last
                # channel status. Meta and sysex never set it.
                if last_status is None:
                    raise SmfError(f"track {t}: running status at {pos} with no prior status")
                status = last_status
            if status == 0xFF:  # meta
                mtype = data[pos]
                pos += 1
                mlen, pos = parse_vlq(data, pos)
                if mtype == 0x51 and mlen == 3:
                    tempos.append((tick, int.from_bytes(data[pos:pos + 3], "big")))
                pos += mlen
                continue
            if (status & 0xF0) == 0xF0:  # sysex or system common
                if status in (0xF0, 0xF7):
                    slen, pos = parse_vlq(data, pos)
                    if pos + slen > end:
                        raise SmfError(f"track {t}: sysex overruns track end")
                    events.append((tick, bytes([status]) + bytes(data[pos:pos + slen])))
                    pos += slen
                else:
                    # MTC, song position, etc.: not synth data, drop.
                    pos += {0xF1: 1, 0xF2: 2, 0xF3: 2, 0xF6: 0}.get(status, 0)
                last_status = None
                continue
            # Channel message (full status, or running status inherited
            # from last_status -- both land here with `status` correct).
            hi = status & 0xF0
            nlen = CH_LEN[hi]
            if pos + nlen > end:
                raise SmfError(f"track {t}: channel message overruns track end")
            events.append((tick, bytes([status]) + bytes(data[pos:pos + nlen])))
            pos += nlen
            last_status = status
        tracks.append(events)
        pos = end
    return fmt, division, tracks, tempos


def tempo_fn(tempos, division):
    """Return a function tick -> microseconds, piecewise-linear between
    tempo changes (a tempo change only takes effect at its event, so
    within a segment microseconds-per-tick is constant)."""
    tm = sorted(tempos)
    if not tm or tm[0][0] > 0:
        tm = [(0, 500000)] + tm  # 120 BPM default before the first tempo
    ticks = [t for t, _ in tm]
    rates = [us / division for _, us in tm]  # us per tick within segment
    # Cumulative time at each tempo change: a segment's start time is
    # the sum of all preceding segments, not its own tempo value.
    cum = [0.0]
    for i in range(1, len(tm)):
        cum.append(cum[-1] + (tm[i][0] - tm[i - 1][0]) * rates[i - 1])

    def to_us(tick):
        i = bisect_right(ticks, tick) - 1
        return cum[i] + (tick - ticks[i]) * rates[i]

    return to_us


def build_blob(data, fps=FPS_DEFAULT, verbose=False):
    fmt, division, tracks, tempos = parse_smf(data)
    to_us = tempo_fn(tempos, division)

    # Merge all tracks, stable by (microseconds, track, file order).
    events = []
    for ti, trk in enumerate(tracks):
        for ei, (tick, ev) in enumerate(trk):
            events.append((to_us(tick), ti, ei, ev))
    events.sort(key=lambda e: (e[0], e[1], e[2]))

    # Quantize to frames and group. Round-to-nearest: +-8 ms of jitter
    # is inaudible at demo tempos; floor would drag every note late.
    frames = {}
    counts = {}
    for us, ti, ei, ev in events:
        f = int(us * fps / 1_000_000 + 0.5)
        frames.setdefault(f, []).append(ev)
        hi = ev[0] & 0xF0
        name = CH_NAME.get(hi, "sysex" if ev[0] in (0xF0, 0xF7) else f"{hi:02x}")
        counts[name] = counts.get(name, 0) + 1

    total_frames = (max(frames) + 1) if frames else 0
    if total_frames > 0xFFFF:
        raise SmfError(f"song is {total_frames} frames; blob header holds 16 bits")

    out = bytearray()
    out += BLOB_MAGIC
    out += bytes([BLOB_VERSION])
    out += struct.pack("<H", total_frames)

    prev = 0
    max_gap = 0
    n_groups = 0
    midi_bytes = 0
    for f in sorted(frames):
        gap = f - prev
        prev = f
        payload = b"".join(frames[f])
        max_gap = max(max_gap, gap)
        n_groups += 1
        midi_bytes += len(payload)
        if gap <= GAP_MAX:
            if gap < GAP_ESCAPE:
                out += bytes([gap])
            else:
                out += bytes([GAP_ESCAPE]) + struct.pack("<H", gap)
        else:
            raise SmfError(f"gap {gap} frames at frame {f} exceeds u16")
        out += struct.pack("<H", len(payload)) + payload

    if verbose:
        print(f"SMF format {fmt}, {len(tracks)} tracks, {division} ticks/quarter")
        print(f"tempo events: " + ", ".join(
            f"tick {t} = {us} us/q ({60_000_000 / us:.1f} BPM)" for t, us in sorted(tempos)))
        for ti, trk in enumerate(tracks):
            if trk:
                print(f"  track {ti}: {len(trk)} events")
        print(f"messages: " + ", ".join(f"{k}={v}" for k, v in sorted(counts.items())))
        print(f"input event bytes: {sum(len(ev) for _, _, _, ev in events)}")
        print(f"blob: {len(out)} bytes, {n_groups} groups, {total_frames} frames "
              f"({total_frames / fps:.1f} s), max gap {max_gap}")
        if midi_bytes != sum(len(ev) for _, _, _, ev in events):
            raise SmfError("byte count mismatch: blob lost or duplicated events")

    return bytes(out)


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("input", help="SMF file (.mid)")
    ap.add_argument("-o", "--output", help="blob file (default: input name + .blob)")
    ap.add_argument("--fps", type=int, default=FPS_DEFAULT,
                    help=f"frame rate to quantize to (default {FPS_DEFAULT})")
    ap.add_argument("-v", "--verbose", action="store_true")
    args = ap.parse_args()

    data = open(args.input, "rb").read()
    blob = build_blob(data, fps=args.fps, verbose=args.verbose)
    out = args.output or (args.input.rsplit(".", 1)[0] + ".blob")
    with open(out, "wb") as fh:
        fh.write(blob)
    print(f"wrote {out} ({len(blob)} bytes)")


if __name__ == "__main__":
    try:
        main()
    except (SmfError, struct.error) as e:
        sys.exit(f"smf2blob: {e}")
