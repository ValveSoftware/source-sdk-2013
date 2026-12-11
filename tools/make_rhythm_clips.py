#!/usr/bin/env python3
"""
@file make_rhythm_clips.py
@brief Cuts rhythm minigame songs into clips so the game can start them at a random point.

Added for this mod; not part of Valve's Source SDK.

The engine can only skip about 4 seconds into a sound, so to start a song partway
through we play a pre-cut clip instead. For every sound/songs/<song>/<song>.mp3 (or
.wav) this writes sound/songs/<song>/clips/<start>_<length>.mp3, where <start> is
where the clip begins in the song and <length> is how long it is, both in whole seconds.

Needs gst-launch-1.0 with the mpg123/vorbis decoders and lamemp3enc.

Usage: tools/make_rhythm_clips.py [mod dir] [--step SECONDS] [--length SECONDS]
"""

import argparse
import shutil
import subprocess
import sys
import tempfile
import wave
from pathlib import Path


def decode_to_wav(src: Path, dst: Path):
    subprocess.run(
        ["gst-launch-1.0", "-q", "filesrc", f"location={src}", "!", "decodebin", "!",
         "audioconvert", "!", "audioresample", "!", "audio/x-raw,format=S16LE,rate=44100,channels=2", "!",
         "wavenc", "!", "filesink", f"location={dst}"],
        check=True)


def encode_mp3(src: Path, dst: Path):
    subprocess.run(
        ["gst-launch-1.0", "-q", "filesrc", f"location={src}", "!", "wavparse", "!", "audioconvert", "!",
         "lamemp3enc", "target=bitrate", "bitrate=192", "cbr=true", "!", "filesink", f"location={dst}"],
        check=True)


def make_clips(song_dir: Path, step: int, length: int):
    name = song_dir.name
    source = next((song_dir / f"{name}{ext}" for ext in (".mp3", ".wav") if (song_dir / f"{name}{ext}").exists()), None)
    if source is None:
        print(f"skipping {name}: no {name}.mp3 or {name}.wav")
        return

    clips_dir = song_dir / "clips"
    if clips_dir.exists():
        shutil.rmtree(clips_dir)
    clips_dir.mkdir()

    with tempfile.TemporaryDirectory() as tmp:
        full = Path(tmp) / "full.wav"
        decode_to_wav(source, full)

        with wave.open(str(full), "rb") as reader:
            rate = reader.getframerate()
            total_seconds = reader.getnframes() / rate

            # Only full-length clips, so every clip covers the whole minigame.
            count = 0
            start = 0
            while start + length <= total_seconds:
                reader.setpos(start * rate)
                frames = reader.readframes(length * rate)

                piece = Path(tmp) / "piece.wav"
                with wave.open(str(piece), "wb") as writer:
                    writer.setparams(reader.getparams())
                    writer.writeframes(frames)

                encode_mp3(piece, clips_dir / f"{start}_{length}.mp3")
                count += 1
                start += step

    print(f"{name}: {count} clips")


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("mod_dir", nargs="?", default=str(Path(__file__).resolve().parent.parent / "game" / "mod_hl2mp"))
    parser.add_argument("--step", type=int, default=10, help="seconds between clip starts")
    parser.add_argument("--length", type=int, default=20, help="seconds per clip; must cover the minigame's duration")
    args = parser.parse_args()

    songs_dir = Path(args.mod_dir) / "sound" / "songs"
    if not songs_dir.is_dir():
        sys.exit(f"no {songs_dir}")

    for song_dir in sorted(p for p in songs_dir.iterdir() if p.is_dir()):
        make_clips(song_dir, args.step, args.length)


if __name__ == "__main__":
    main()
