#!/usr/bin/env python3
"""Codebeat continuous voice recognizer (Jarvis-style).

Keeps the microphone stream open, segments speech with a simple energy
VAD (with pre-roll so the first syllable is never clipped), and transcribes
each utterance with a Whisper model that is loaded ONCE for the lifetime
of the process. This replaces the old record-fixed-window -> probe-sources
-> reload-model per capture cycle, which spent most of its time deaf.

Input source (first that works):
  parec (PulseAudio/PipeWire compat) -> ffmpeg pulse -> arecord raw
Or `--stdin` / `--wav-file` for tests and pipes.

Output (stdout): one JSON object per line (default) or plain transcript
lines (`--plain`, used by the standby daemon):
  {"event":"ready","source":...,"model":...}
  {"event":"speech_start"}
  {"event":"transcript","text":...,"rms":...,"peak":...,"duration_s":...}
  {"event":"error","message":...}

Control (stdin, streaming modes only): JSON lines
  {"command":"pause"} / {"command":"resume"}
While paused the audio stream is drained (so the recorder never blocks)
but no VAD/transcription happens — the GUI pauses us while it speaks.

Env:
  CODEBEAT_PULSE_SOURCE   mic source ("default" normally; *.monitor rejected)
  CODEBEAT_WHISPER_MODEL  default base.en
  CODEBEAT_VOICE_ONCE_TIMEOUT_S  --once mode give-up wait (default 12)
  CODEBEAT_VAD_FLOOR      absolute RMS floor for speech (default 0.008)
"""

import argparse
import json
import os
import select
import subprocess
import sys
import wave
from collections import deque
from pathlib import Path

import numpy as np

RATE = 16000
FRAME_MS = 30
FRAME_SAMPLES = RATE * FRAME_MS // 1000
FRAME_BYTES = FRAME_SAMPLES * 2

ROOT = Path(__file__).resolve().parents[1]
LAST_VOICE_WAV = ROOT / "data" / "processed" / "last_voice.wav"


def log(*args):
    print("[voice_server]", *args, file=sys.stderr, flush=True)


def emit(obj, plain=False):
    if plain:
        if obj.get("event") == "transcript" and obj.get("text"):
            print(obj["text"], flush=True)
        return
    print(json.dumps(obj), flush=True)


def sane_source(raw):
    src = (raw or "default").strip()
    # A *.monitor source records speaker output, never the microphone.
    if src.endswith(".monitor") or ".sink.monitor" in src:
        log(f"rejecting monitor source {src!r}, falling back to 'default'")
        return "default"
    return src or "default"


def open_audio_stream(source, use_stdin):
    if use_stdin:
        return None, sys.stdin.buffer
    attempts = []
    if source != "default":
        attempts.append(["parec", "--device", source, "--format=s16le",
                         "--rate=16000", "--channels=1", "--latency-msec=50"])
    attempts.append(["parec", "--format=s16le", "--rate=16000",
                     "--channels=1", "--latency-msec=50"])
    if source != "default":
        attempts.append(["parec", "--device", source, "--format=s16le",
                         "--rate=16000", "--channels=1", "--latency-msec=50"])
    attempts.append(["ffmpeg", "-loglevel", "error", "-f", "pulse", "-i", source,
                     "-ac", "1", "-ar", "16000", "-f", "s16le", "-"])
    attempts.append(["arecord", "-q", "-f", "S16_LE", "-r", "16000", "-c", "1", "-t", "raw"])
    last_err = None
    for cmd in attempts:
        try:
            proc = subprocess.Popen(cmd, stdout=subprocess.PIPE, stderr=subprocess.DEVNULL)
            if proc.stdout is not None:
                log("audio source:", " ".join(cmd))
                return proc, proc.stdout
        except Exception as e:  # missing binary etc.
            last_err = e
            continue
    raise RuntimeError(f"no working audio recorder (parec/ffmpeg/arecord): {last_err}")


def save_last_voice(audio_f32):
    try:
        LAST_VOICE_WAV.parent.mkdir(parents=True, exist_ok=True)
        pcm = (np.clip(audio_f32, -1.0, 1.0) * 32767).astype(np.int16)
        with wave.open(str(LAST_VOICE_WAV), "wb") as wf:
            wf.setnchannels(1)
            wf.setsampwidth(2)
            wf.setframerate(RATE)
            wf.writeframes(pcm.tobytes())
    except Exception as e:
        log("save_last_voice failed:", e)


class Recognizer:
    def __init__(self, model_name):
        os.environ.setdefault("CUDA_VISIBLE_DEVICES", "")
        import whisper  # imported here so --help works without the dep

        self.model = whisper.load_model(model_name)
        self.model_name = model_name

    def transcribe(self, audio_f32):
        if audio_f32.size == 0:
            return ""
        rms = float(np.sqrt(np.mean(np.square(audio_f32)))) if audio_f32.size else 0.0
        work = audio_f32
        if 0 < rms < 0.09:
            gain = min(10.0, 0.09 / max(rms, 1e-6))
            work = np.clip(audio_f32 * gain, -1.0, 1.0)
        result = self.model.transcribe(
            work,
            verbose=False,
            condition_on_previous_text=False,
            fp16=False,
            temperature=0,
            language="en",
            no_speech_threshold=0.6,
            initial_prompt=(
                "Hey Codebeat. Voice commands: open terminal, open Chrome, "
                "open VS Code, status, lock, what time is it, search the web."
            ),
        )
        text = (result.get("text") or "").strip()
        # Silence/noise hallucination guard: Whisper repeats one token
        # ("no no no...") on near-silent room tone. Drop those.
        words = text.split()
        if len(words) >= 8:
            from collections import Counter
            top_word, top_count = Counter(w.lower().strip(".,!?") for w in words).most_common(1)[0]
            if top_word and top_count / len(words) > 0.55:
                return ""
        if rms < 0.004:
            return ""
        # Whisper loves splitting the wake word; put it back together so
        # downstream wake matching sees one token. (Fuzzy matching in the
        # GUI covers the remaining mis-hearings like "Clickobeat".)
        import re
        text = re.sub(r"(?i)\bcode\s+beat\b", "Codebeat", text)
        return text


class VadSegmenter:
    """Energy VAD with pre-roll. Feed 30ms frames, get utterances out."""

    def __init__(self, floor=0.008):
        self.floor = floor
        self.noise = 0.004
        self.pre_roll = deque(maxlen=14)  # ~420ms
        self.in_speech = False
        self.above = 0
        self.below = 0
        self.frames = []

    @property
    def threshold(self):
        return max(self.floor, self.noise * 2.5)

    def feed(self, frame):
        """Returns (utterance_or_None, speech_started_bool)."""
        rms = float(np.sqrt(np.mean(np.square(frame)))) if frame.size else 0.0
        if not self.in_speech:
            # Track the noise floor slowly, only from non-speech frames.
            if rms < self.threshold:
                self.noise = min(0.02, 0.995 * self.noise + 0.005 * rms)
            if rms >= self.threshold:
                self.above += 1
            else:
                self.above = 0
            self.pre_roll.append(frame)
            if self.above >= 4:  # ~120ms sustained = speech onset
                self.in_speech = True
                self.below = 0
                self.frames = list(self.pre_roll)
                return None, True
            return None, False

        self.frames.append(frame)
        if rms < self.threshold * 0.7:
            self.below += 1
        else:
            self.below = 0
        if self.below >= 27:  # ~800ms silence = end of utterance
            return self._finish(), False
        if len(self.frames) > RATE * 20 // FRAME_SAMPLES:  # 20s hard cap
            return self._finish(), False
        return None, False

    def _finish(self):
        self.in_speech = False
        self.above = 0
        self.below = 0
        audio = np.concatenate(self.frames) if self.frames else np.zeros(0, dtype=np.float32)
        self.frames = []
        return audio

    def flush(self):
        if self.in_speech and self.frames:
            return self._finish()
        return None


def read_exact(stream, n):
    buf = b""
    while len(buf) < n:
        chunk = stream.read(n - len(buf))
        if not chunk:
            return buf if buf else None
        buf += chunk
    return buf


def main():
    ap = argparse.ArgumentParser(description="Codebeat continuous voice recognizer")
    ap.add_argument("--source", default=os.environ.get("CODEBEAT_PULSE_SOURCE", "default"))
    ap.add_argument("--model", default=os.environ.get("CODEBEAT_WHISPER_MODEL", "base.en"))
    ap.add_argument("--plain", action="store_true", help="print transcript text only")
    ap.add_argument("--once", action="store_true", help="capture one utterance and exit")
    ap.add_argument("--stdin", action="store_true", help="read raw s16le PCM from stdin")
    ap.add_argument("--wav-file", help="process this wav file through the pipeline, then exit")
    args = ap.parse_args()

    source = sane_source(args.source)
    floor = float(os.environ.get("CODEBEAT_VAD_FLOOR", "0.008") or 0.008)

    try:
        recognizer = Recognizer(args.model)
    except Exception as e:
        emit({"event": "error", "message": f"Whisper unavailable ({args.model}): {e}. "
                                          "Install with: pip install openai-whisper (in .venv)"},
             plain=args.plain)
        return 6

    proc = None
    stream = sys.stdin.buffer
    if args.wav_file:
        with wave.open(args.wav_file, "rb") as wf:
            raw_all = wf.readframes(wf.getnframes())
            ch, rate = wf.getnchannels(), wf.getframerate()
        a = np.frombuffer(raw_all, dtype=np.int16).astype(np.float32) / 32768.0
        if ch > 1:
            a = a.reshape(-1, ch).mean(axis=1)
        if rate != RATE and a.size:
            n_out = int(a.size * RATE / rate)
            a = np.interp(np.linspace(0, a.size - 1, n_out),
                          np.arange(a.size), a).astype(np.float32)
        import io
        stream = io.BytesIO((np.clip(a, -1, 1) * 32767).astype(np.int16).tobytes())
        log("wav_file:", args.wav_file, "rate", rate)
    elif not args.stdin:
        try:
            proc, stream = open_audio_stream(source, use_stdin=False)
        except Exception as e:
            emit({"event": "error", "message": str(e)}, plain=args.plain)
            return 3

    emit({"event": "ready", "source": source if not args.stdin else "stdin",
          "model": args.model}, plain=args.plain)
    log("ready source=", source, "model=", args.model)

    vad = VadSegmenter(floor=floor)
    seg = vad
    paused = False
    control_fd = None
    if proc is not None:
        control_fd = sys.stdin.fileno()

    import time
    once_deadline = None
    if args.once:
        once_deadline = time.monotonic() + float(
            os.environ.get("CODEBEAT_VOICE_ONCE_TIMEOUT_S", "12") or 12)

    def handle_utterance(audio):
        nonlocal once_deadline
        if audio is None or audio.size < int(0.35 * RATE):
            return None  # click / cough / door slam: not a command
        save_last_voice(audio)
        rms = float(np.sqrt(np.mean(np.square(audio))))
        peak = float(np.max(np.abs(audio)))
        try:
            text = recognizer.transcribe(audio)
        except Exception as e:
            emit({"event": "error", "message": f"transcription failed: {e}"}, plain=args.plain)
            return None
        if text:
            emit({"event": "transcript", "text": text, "rms": round(rms, 5),
                  "peak": round(peak, 4), "duration_s": round(audio.size / RATE, 2)},
                 plain=args.plain)
            return text
        return ""

    exit_code = 0
    stop_requested = False
    control_buf = b""
    while True:
        # Control channel (pause/resume) without blocking audio reads.
        if control_fd is not None:
            r, _, _ = select.select([control_fd], [], [], 0)
            if r:
                try:
                    chunk = os.read(control_fd, 4096)
                except BlockingIOError:
                    chunk = b""
                if chunk:
                    control_buf += chunk
                    while b"\n" in control_buf:
                        line, control_buf = control_buf.split(b"\n", 1)
                        line = line.strip()
                        if not line:
                            continue
                        try:
                            cmd = json.loads(line).get("command", "")
                        except Exception:
                            continue
                        if cmd == "pause":
                            paused = True
                            log("paused")
                        elif cmd == "stop":
                            # Manual stop (push-to-talk toggle): flush the
                            # current segment through transcription and exit.
                            stop_requested = True
                        elif cmd == "resume":
                            paused = False
                            seg.frames = []
                            seg.in_speech = False
                            seg.above = seg.below = 0
                            seg.pre_roll.clear()
                            log("resumed")

        if stop_requested:
            result = handle_utterance(seg.flush())
            exit_code = 0 if result else 4
            break

        raw = read_exact(stream, FRAME_BYTES)
        if raw is None:
            tail = seg.flush()
            handle_utterance(tail)
            break
        if len(raw) < FRAME_BYTES:
            frame = np.frombuffer(raw + b"\x00" * (FRAME_BYTES - len(raw)),
                                  dtype=np.int16).astype(np.float32) / 32768.0
        else:
            frame = np.frombuffer(raw, dtype=np.int16).astype(np.float32) / 32768.0

        if paused:
            continue

        utterance, started = seg.feed(frame)
        if started:
            emit({"event": "speech_start"}, plain=args.plain)
        if utterance is not None:
            result = handle_utterance(utterance)
            if args.once:
                exit_code = 0 if result else 4
                break
        if args.once and once_deadline is not None and time.monotonic() > once_deadline:
            emit({"event": "error", "message": "no speech detected (timeout)"}, plain=args.plain)
            exit_code = 4
            break
        if args.wav_file or args.stdin:
            if len(raw) < FRAME_BYTES:
                break

    if proc is not None:
        try:
            proc.terminate()
        except Exception:
            pass
    return exit_code


if __name__ == "__main__":
    raise SystemExit(main())
