#!/usr/bin/env python3
"""Generates source/music_data.c and source/music.h: original 8-bit PCM music loops.

Three looping tracks (8-bit signed PCM, 11025 Hz, mono), synthesized from simple
oscillators (pulse, triangle, noise) in an 80s arcade / chiptune style:

  mus_title - slow, moody synth theme for the title screen (100 BPM, 8 bars)
  mus_stage - driving fight theme for the street waves      (150 BPM, 16 bars)
  mus_boss  - faster, heavier theme for Baron Vex           (168 BPM, 8 bars)

Everything here is written from scratch; no samples or existing tunes are used.
"""
import math, random

RATE = 11025
TWO_PI = 2.0 * math.pi

# ------------------------------------------------------------ note names ---
_BASE = {'C': 0, 'D': 2, 'E': 4, 'F': 5, 'G': 7, 'A': 9, 'B': 11}


def midi(name):
    """'A4' -> 69, 'C#5' -> 73, 'Bb2' -> 46."""
    n = _BASE[name[0]]
    i = 1
    while i < len(name) and name[i] in '#b':
        n += 1 if name[i] == '#' else -1
        i += 1
    return n + 12 * (int(name[i:]) + 1)


def freq(m):
    return 440.0 * (2.0 ** ((m - 69) / 12.0))


# chord table: name -> (bass root midi, [three chord tones for the arpeggio])
CH = {
    'Am': (45, [57, 60, 64]),   # A2 | A3 C4 E4
    'F':  (41, [53, 57, 60]),   # F2 | F3 A3 C4
    'C':  (36, [55, 60, 64]),   # C2 | G3 C4 E4
    'G':  (43, [55, 59, 62]),   # G2 | G3 B3 D4
    'Dm': (38, [53, 57, 62]),   # D2 | F3 A3 D4
    'E':  (40, [52, 56, 59]),   # E2 | E3 G#3 B3
    'Em': (40, [52, 55, 59]),   # E2 | E3 G3 B3
    'D':  (38, [50, 54, 57]),   # D2 | D3 F#3 A3
    'B':  (47, [59, 63, 66]),   # B2 | B3 D#4 F#4
}

# ------------------------------------------------------------ oscillators ---
def tone(buf, start, nsamp, f, vol, wave='pulse', duty=0.5, attack=0.004,
         decay=0.10, sustain=0.6, release=0.02, vib=0.0, vib_rate=5.5,
         vib_delay=0.12):
    """Adds one note to buf (wraps around the end so loops stay seamless)."""
    n = len(buf)
    ph = 0.0
    dt = 1.0 / RATE
    att = max(1, int(attack * RATE))
    dec = max(1, int(decay * RATE))
    rel = max(1, int(release * RATE))
    dec_end = att + dec
    vib_on = vib != 0.0
    for i in range(nsamp):
        if vib_on and i > vib_delay * RATE:
            t = (i / RATE) - vib_delay
            fv = f * (1.0 + vib * math.sin(TWO_PI * vib_rate * t))
        else:
            fv = f
        ph += fv * dt
        if wave == 'pulse':
            p = ph - int(ph)
            s = 1.0 if p < duty else -1.0
        elif wave == 'tri':
            p = ph - int(ph)
            s = 4.0 * p - 1.0 if p < 0.5 else 3.0 - 4.0 * p
        elif wave == 'saw':
            p = ph - int(ph)
            s = 2.0 * p - 1.0
        else:
            s = math.sin(TWO_PI * ph)
        if i < att:
            e = i / att
        elif i < dec_end:
            e = 1.0 + (sustain - 1.0) * ((i - att) / dec)
        else:
            e = sustain
        rem = nsamp - i
        if rem < rel:
            e *= rem / rel
        buf[(start + i) % n] += s * e * vol


def kick(buf, start, vol=0.85, f0=150.0, f1=46.0, dur=0.11):
    n = len(buf)
    ns = int(dur * RATE)
    ph = 0.0
    for i in range(ns):
        t = i / ns
        f = f1 + (f0 - f1) * ((1.0 - t) ** 2.2)
        ph += f / RATE
        buf[(start + i) % n] += math.sin(TWO_PI * ph) * ((1.0 - t) ** 1.6) * vol


def snare(buf, start, rng, vol=0.5, dur=0.14, tone_hz=185.0, decay=1.6):
    n = len(buf)
    ns = int(dur * RATE)
    ph = 0.0
    for i in range(ns):
        t = i / ns
        ph += tone_hz * (1.0 - 0.35 * t) / RATE
        s = rng.uniform(-1.0, 1.0) * 0.8 + math.sin(TWO_PI * ph) * 0.35
        buf[(start + i) % n] += s * ((1.0 - t) ** decay) * vol


def hat(buf, start, rng, vol=0.15, dur=0.035, decay=1.2):
    n = len(buf)
    ns = int(dur * RATE)
    prev = 0.0
    for i in range(ns):
        t = i / ns
        x = rng.uniform(-1.0, 1.0)
        buf[(start + i) % n] += (x - prev) * ((1.0 - t) ** decay) * vol
        prev = x


def crash(buf, start, rng, vol=0.3, dur=0.8):
    n = len(buf)
    ns = int(dur * RATE)
    prev = 0.0
    for i in range(ns):
        t = i / ns
        x = rng.uniform(-1.0, 1.0)
        buf[(start + i) % n] += (x - prev * 0.6) * ((1.0 - t) ** 2.0) * vol
        prev = x


# ------------------------------------------------------------------ song ---
class Song:
    def __init__(self, bpm, chords, seed):
        self.chords = chords
        self.bars = len(chords)
        self.len = int(round(self.bars * 4 * 60.0 / bpm * RATE))
        self.len -= self.len % 4              # whole 32-bit words for the sound hardware
        self.buf = [0.0] * self.len
        self.beat = self.len / (RATE * self.bars * 4.0)
        self.rng = random.Random(seed)

    def pos(self, bar, beat=0.0):
        return int(round((bar * 4.0 + beat) * self.beat * RATE))

    def samples(self, beats):
        return max(1, int(round(beats * self.beat * RATE)))


def add_bass(s, pattern, wave='tri', vol=0.5, gate=0.86, decay=0.12, sustain=0.62, attack=0.003):
    """pattern: semitone offsets from the chord root, spread over one bar."""
    step = 4.0 / len(pattern)
    for b, ch in enumerate(s.chords):
        root = CH[ch][0]
        for k, off in enumerate(pattern):
            if off is None:
                continue
            tone(s.buf, s.pos(b, k * step), s.samples(step * gate), freq(root + off), vol,
                 wave=wave, duty=0.5, attack=attack, decay=decay, sustain=sustain, release=0.012)


def add_arp(buf, s, seq, step, duty=0.125, vol=0.17, gate=0.78, octave=0):
    """seq: indexes into [t0, t1, t2, t0+12, t1+12, t2+12] of the chord."""
    for b, ch in enumerate(s.chords):
        t0, t1, t2 = CH[ch][1]
        ext = [t0, t1, t2, t0 + 12, t1 + 12, t2 + 12]
        for k, idx in enumerate(seq):
            if idx is None:
                continue
            tone(buf, s.pos(b, k * step), s.samples(step * gate), freq(ext[idx] + octave), vol,
                 wave='pulse', duty=duty, attack=0.002, decay=0.05, sustain=0.45, release=0.01)


def add_lead(buf, s, bars, vol=0.33, duty=0.25, gate=0.9, sustain=0.62, vib=0.006,
             attack=0.006, decay=0.10, release=0.025):
    """bars: one list per bar of (note name or None, beats). Each bar must hold 4 beats."""
    for b, notes in enumerate(bars):
        t = 0.0
        for name, beats in notes:
            if name is not None:
                tone(buf, s.pos(b, t), s.samples(beats * gate), freq(midi(name)), vol,
                     wave='pulse', duty=duty, attack=attack, decay=decay, sustain=sustain,
                     release=release, vib=vib)
            t += beats
        assert abs(t - 4.0) < 1e-6, "bar %d (%s) holds %s beats, not 4" % (b, s.chords[b], t)


def add_pad(s, vol=0.075, duty=0.5, attack=0.09, release=0.22, detune=0.004):
    for b, ch in enumerate(s.chords):
        for m in CH[ch][1]:
            for d in (1.0 - detune, 1.0 + detune):
                tone(s.buf, s.pos(b, 0.0), s.samples(3.86), freq(m) * d, vol * 0.5,
                     wave='pulse', duty=duty, attack=attack, decay=0.01, sustain=0.9, release=release)


def add_echo(dst, src, delay_beats, gain, s):
    d = s.samples(delay_beats)
    n = len(dst)
    for i in range(n):
        v = src[i]
        if v != 0.0:
            dst[(i + d) % n] += v * gain


def add_drums(s, kicks, snares, hats, step=0.25, kick_vol=0.85, snare_vol=0.5,
              hat_vol=0.15, snare_dur=0.14, snare_decay=1.6, snare_tone=185.0,
              crashes=(), crash_vol=0.3):
    """kicks / snares / hats: lists of 16th-step indexes; either one list (same
    every bar) or a list of lists (cycled bar by bar)."""
    def per_bar(p):
        if p and isinstance(p[0], (list, tuple)):
            return p
        return [p]
    kb, sb, hb = per_bar(kicks), per_bar(snares), per_bar(hats)
    for b in range(s.bars):
        for k in kb[b % len(kb)]:
            kick(s.buf, s.pos(b, k * step), kick_vol)
        for k in sb[b % len(sb)]:
            snare(s.buf, s.pos(b, k * step), s.rng, snare_vol, snare_dur, snare_tone, snare_decay)
        for k in hb[b % len(hb)]:
            hat(s.buf, s.pos(b, k * step), s.rng, hat_vol * (1.0 if k % 4 == 0 else 0.62))
        if b in crashes:
            crash(s.buf, s.pos(b, 0.0), s.rng, crash_vol)


# ------------------------------------------------------------------ title ---
def make_title():
    s = Song(100, ['Am', 'F', 'C', 'G', 'Am', 'F', 'Dm', 'Em'], seed=101)
    add_pad(s, vol=0.085, duty=0.5, attack=0.10, release=0.25)
    add_bass(s, [0, 0, 7, 12], wave='tri', vol=0.5, gate=0.94, decay=0.22, sustain=0.72)
    # shimmering eighth-note arpeggio with echo
    arp = [0.0] * s.len
    add_arp(arp, s, [0, 1, 2, 3, 4, 5, 4, 3], step=0.5, duty=0.25, vol=0.15, gate=0.74)
    tmp = list(arp)
    add_echo(arp, tmp, 0.5, 0.40, s)
    tmp = list(arp)
    add_echo(arp, tmp, 1.0, 0.18, s)
    for i in range(s.len):
        s.buf[i] += arp[i]
    # slow lead melody with vibrato and echo
    lead = [0.0] * s.len
    add_lead(lead, s, [
        [('E5', 1.5), ('A5', 0.5), ('G5', 1.0), ('E5', 1.0)],
        [('C5', 1.0), ('F5', 1.0), ('A5', 1.5), ('G5', 0.5)],
        [('E5', 1.0), ('G5', 1.0), ('C6', 1.5), ('B5', 0.5)],
        [('D5', 1.0), ('G5', 1.0), ('B5', 1.0), ('A5', 1.0)],
        [('E5', 0.5), ('A5', 1.5), ('C6', 1.0), ('B5', 0.5), ('A5', 0.5)],
        [('A5', 1.0), ('G5', 0.5), ('F5', 0.5), ('E5', 1.0), ('C5', 1.0)],
        [('D5', 1.0), ('F5', 1.0), ('A5', 1.0), ('D6', 1.0)],
        [('B5', 1.0), ('G5', 1.0), ('E5', 1.0), ('D5', 0.5), (None, 0.5)],
    ], vol=0.32, duty=0.5, gate=0.93, sustain=0.72, vib=0.008, attack=0.012, decay=0.16, release=0.04)
    tmp = list(lead)
    add_echo(lead, tmp, 0.5, 0.38, s)
    tmp = list(lead)
    add_echo(lead, tmp, 1.0, 0.16, s)
    for i in range(s.len):
        s.buf[i] += lead[i]
    # understated beat with a big gated snare
    add_drums(s, kicks=[0, 10], snares=[4, 12], hats=[0, 2, 4, 6, 8, 10, 12, 14],
              kick_vol=0.68, snare_vol=0.30, hat_vol=0.085, snare_dur=0.30, snare_decay=0.9,
              snare_tone=170.0, crashes=(0,), crash_vol=0.16)
    return s


# ------------------------------------------------------------------ stage ---
def make_stage():
    s = Song(150, ['Am', 'F', 'C', 'G', 'Am', 'F', 'C', 'G',
                   'Am', 'F', 'Dm', 'E', 'Am', 'F', 'G', 'E'], seed=202)
    add_bass(s, [0, 0, 12, 0, 0, 12, 0, 7], wave='tri', vol=0.52, gate=0.85, decay=0.10, sustain=0.62)
    add_arp(s.buf, s, [0, 1, 2, 3, 4, 5, 4, 3, 2, 1, 2, 3, 4, 5, 4, 3], step=0.25, duty=0.125,
            vol=0.16, gate=0.75)
    lead = [0.0] * s.len
    add_lead(lead, s, [
        # A section: the main hook
        [('E5', 0.5), ('E5', 0.5), ('A5', 1.0), ('G5', 0.5), ('E5', 0.5), ('C5', 0.5), ('D5', 0.5)],
        [('E5', 0.5), ('E5', 0.5), ('A5', 1.0), ('G5', 0.5), ('A5', 0.5), ('C6', 0.5), ('A5', 0.5)],
        [('G5', 0.5), ('G5', 0.5), ('C6', 1.0), ('B5', 0.5), ('G5', 0.5), ('E5', 0.5), ('G5', 0.5)],
        [('D5', 0.5), ('D5', 0.5), ('G5', 1.0), ('B5', 0.5), ('A5', 0.5), ('G5', 0.5), ('D5', 0.5)],
        [('E5', 0.5), ('E5', 0.5), ('A5', 1.0), ('G5', 0.5), ('E5', 0.5), ('C5', 0.5), ('D5', 0.5)],
        [('E5', 0.5), ('F5', 0.5), ('A5', 1.0), ('C6', 0.5), ('A5', 0.5), ('G5', 0.5), ('F5', 0.5)],
        [('E5', 0.5), ('G5', 0.5), ('C6', 1.0), ('B5', 0.5), ('C6', 0.5), ('D6', 0.5), ('E6', 0.5)],
        [('D6', 0.5), ('B5', 0.5), ('G5', 1.0), ('A5', 0.5), ('B5', 0.5), ('C6', 0.5), (None, 0.5)],
        # B section: faster, higher variation
        [('A5', 0.25), ('C6', 0.25), ('E6', 0.5), ('E6', 0.5), ('D6', 0.25), ('C6', 0.25), ('E6', 1.0),
         ('C6', 0.25), ('A5', 0.25), ('C6', 0.5)],
        [('F5', 0.25), ('A5', 0.25), ('C6', 0.5), ('C6', 0.5), ('B5', 0.25), ('A5', 0.25), ('C6', 1.0),
         ('A5', 0.5), ('F5', 0.5)],
        [('D5', 0.25), ('F5', 0.25), ('A5', 0.5), ('A5', 0.5), ('G5', 0.25), ('F5', 0.25), ('A5', 1.0),
         ('F5', 0.25), ('D5', 0.25), ('A5', 0.5)],
        [('E5', 0.25), ('G#5', 0.25), ('B5', 0.5), ('B5', 0.5), ('A5', 0.25), ('G#5', 0.25), ('B5', 1.0),
         ('G#5', 0.5), ('E5', 0.5)],
        [('A5', 0.25), ('C6', 0.25), ('E6', 0.5), ('E6', 0.5), ('D6', 0.25), ('C6', 0.25), ('E6', 1.0),
         ('C6', 0.25), ('A5', 0.25), ('C6', 0.5)],
        [('F5', 0.25), ('A5', 0.25), ('C6', 0.5), ('C6', 0.5), ('B5', 0.25), ('A5', 0.25), ('C6', 1.0),
         ('B5', 0.25), ('C6', 0.25), ('D6', 0.5)],
        [('D6', 0.25), ('B5', 0.25), ('G5', 0.5), ('B5', 0.5), ('D6', 0.25), ('C6', 0.25), ('B5', 0.5),
         ('G5', 0.5), ('A5', 0.5), ('B5', 0.5)],
        [('E6', 0.5), ('D6', 0.5), ('B5', 0.5), ('G#5', 0.5), ('A5', 0.25), ('G#5', 0.25), ('A5', 0.25),
         ('B5', 0.25), ('G#5', 1.0)],
    ], vol=0.31, duty=0.25, gate=0.9, sustain=0.62, vib=0.006)
    tmp = list(lead)
    add_echo(lead, tmp, 0.5, 0.30, s)
    tmp = list(lead)
    add_echo(lead, tmp, 1.0, 0.12, s)
    for i in range(s.len):
        s.buf[i] += lead[i]
    add_drums(s,
              kicks=[[0, 8, 10], [0, 6, 8]],
              snares=[4, 12],
              hats=[0, 2, 4, 6, 8, 10, 12, 14],
              kick_vol=0.86, snare_vol=0.46, hat_vol=0.15, crashes=(0, 8), crash_vol=0.30)
    # snare fills at the end of bars 8 and 16 (16th notes)
    for b in (7, 15):
        for k, v in ((13, 0.34), (14, 0.42), (15, 0.52)):
            snare(s.buf, s.pos(b, k * 0.25), s.rng, v, 0.07, 200.0, 1.4)
    return s


# ------------------------------------------------------------------- boss ---
def make_boss():
    s = Song(168, ['Em', 'Em', 'C', 'D', 'Em', 'C', 'D', 'B'], seed=303)
    add_bass(s, [0, 0, 12, 0, 0, 12, 12, 7], wave='pulse', vol=0.30, gate=0.82, decay=0.08, sustain=0.70)
    add_arp(s.buf, s, [0, 1, 2, 3, 4, 5, 4, 3, 2, 1, 0, 1, 2, 3, 4, 5], step=0.25, duty=0.125,
            vol=0.15, gate=0.74, octave=12)
    lead = [0.0] * s.len
    add_lead(lead, s, [
        [('E5', 0.25), ('E5', 0.25), ('G5', 0.25), ('B5', 0.25), ('B5', 0.25), ('A5', 0.25), ('G5', 0.25),
         ('E5', 0.25), ('F#5', 0.25), ('G5', 0.25), ('A5', 0.25), ('B5', 0.25), ('B5', 0.5), ('A5', 0.25),
         ('G5', 0.25)],
        [('G5', 0.25), ('B5', 0.5), ('B5', 0.25), ('A5', 0.25), ('G5', 0.25), ('E5', 0.25), ('F#5', 0.25),
         ('G5', 0.25), ('B5', 0.25), ('D6', 0.5), ('D6', 0.25), ('B5', 0.25), ('G5', 0.25), ('F#5', 0.25)],
        [('G5', 0.25), ('G5', 0.25), ('C6', 0.5), ('C6', 0.25), ('B5', 0.25), ('A5', 0.25), ('G5', 0.25),
         ('E5', 0.5), ('G5', 0.25), ('A5', 0.25), ('C6', 0.5), ('D6', 0.25), ('E6', 0.25)],
        [('D5', 0.25), ('F#5', 0.25), ('A5', 0.5), ('A5', 0.25), ('G5', 0.25), ('F#5', 0.25), ('D5', 0.25),
         ('E5', 0.25), ('F#5', 0.25), ('A5', 0.5), ('B5', 0.5), ('A5', 0.5)],
        [('B5', 0.25), ('E6', 0.25), ('E6', 0.25), ('D6', 0.25), ('B5', 0.5), ('G5', 0.25), ('B5', 0.25),
         ('D6', 0.25), ('E6', 0.25), ('D6', 0.25), ('B5', 0.25), ('A5', 0.25), ('G5', 0.25), ('F#5', 0.25),
         ('E5', 0.25)],
        [('C6', 0.5), ('B5', 0.25), ('G5', 0.25), ('E5', 0.5), ('G5', 0.25), ('C6', 0.25), ('E6', 0.5),
         ('D6', 0.25), ('C6', 0.25), ('B5', 0.25), ('G5', 0.25), ('B5', 0.5)],
        [('D6', 0.25), ('A5', 0.25), ('F#5', 0.25), ('A5', 0.25), ('D6', 0.5), ('C6', 0.25), ('B5', 0.25),
         ('A5', 0.25), ('F#5', 0.25), ('A5', 0.25), ('B5', 0.25), ('C6', 0.25), ('D6', 0.25), ('E6', 0.25),
         ('D6', 0.25)],
        [('B5', 0.5), ('B5', 0.25), ('A5', 0.25), ('G5', 0.25), ('F#5', 0.25), ('E5', 0.5), ('F#5', 0.25),
         ('G5', 0.25), ('B5', 0.25), ('C6', 0.25), ('B5', 0.25), ('D#6', 0.5), ('B5', 0.25)],
    ], vol=0.30, duty=0.25, gate=0.9, sustain=0.64, vib=0.005)
    tmp = list(lead)
    add_echo(lead, tmp, 0.5, 0.25, s)
    for i in range(s.len):
        s.buf[i] += lead[i]
    add_drums(s, kicks=[0, 3, 8, 11], snares=[4, 12], hats=[0, 2, 4, 6, 8, 10, 12, 14],
              kick_vol=0.88, snare_vol=0.50, hat_vol=0.15, crashes=(0, 4), crash_vol=0.30)
    # closing snare roll into the loop point
    for k, v in ((13, 0.32), (14, 0.42), (15, 0.54)):
        snare(s.buf, s.pos(7, k * 0.25), s.rng, v, 0.07, 200.0, 1.4)
    return s


# ----------------------------------------------------------------- output ---
def finish(buf, peak=114):
    hi = max(abs(v) for v in buf) or 1.0
    k = peak / hi
    return [max(-127, min(127, int(round(v * k)))) for v in buf]


def main():
    songs = [('mus_title', make_title()), ('mus_stage', make_stage()), ('mus_boss', make_boss())]
    c = ["/* music_data.c - generated by tools/gen_music.py. 8-bit signed PCM, 11025 Hz mono loops. */",
         '#include "music.h"', ""]
    h = ["/* music.h - looping music tracks (see music_data.c). */",
         "#ifndef MUSIC_H", "#define MUSIC_H", '#include "gfx.h"', ""]
    info = {}
    for name, s in songs:
        data = finish(s.buf)
        assert len(data) % 4 == 0
        c.append("const s8 %s[%d] __attribute__((aligned(4))) = {" % (name, len(data)))
        for i in range(0, len(data), 20):
            c.append("\t" + ", ".join(str(v) for v in data[i:i + 20]) + ",")
        c.append("};")
        c.append("const int %s_len = %d;" % (name, len(data)))
        c.append("")
        h.append("extern const s8 %s[%d] __attribute__((aligned(4)));" % (name, len(data)))
        h.append("extern const int %s_len;" % name)
        info[name] = (len(data), round(len(data) / RATE, 2))
    h += ["", "#endif", ""]
    open("source/music_data.c", "w").write("\n".join(c))
    open("source/music.h", "w").write("\n".join(h))
    for name, (n, sec) in info.items():
        print("  %s: %d bytes, %.2f s loop" % (name, n, sec))
    print("wrote source/music_data.c and source/music.h")


if __name__ == '__main__':
    main()
