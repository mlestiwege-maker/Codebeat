# Codebeat

Codebeat is a local, privacy-first AI assistant built from scratch in C++20 with a Qt6 desktop shell, face/passkey authentication, voice control, system command execution, persistent memory, and an optional local LLM backend via Ollama.

**100% free and local by default** — no API keys, accounts, or cloud services required. The LLM runs on your machine via Ollama (free binaries/models), speech-to-text is local Whisper, TTS uses speech-dispatcher/espeak (Piper optional), and face/voice matching runs locally with OpenCV/NumPy. OpenAI-compatible routing exists but is **off by default** and purely optional.

## Features

- C++20 ML engine: tensor ops, autodiff tape, AdamW optimizer
- Byte-level tokenizer + transformer scaffolding with a real next-token training loop
- Qt6 desktop GUI with black premium theme and neon accents
- Splash-screen authentication (wake word / passkey) with optional face enrollment
- Voice control with wake-word standby, TTS (piper / spd-say / espeak), and Whisper transcription
- Local AI routing via Ollama (llama3, deepseek-coder, mistral, phi) or OpenAI-compatible APIs
- System control: open apps, shell commands, browser, downloads, processes, battery, screenshots
- Persistent personal memory (short-term, long-term, preferences) and knowledge corpus
- Plugin system (JSON command plugins)
- System tray, background standby listener daemon, and autostart support
- **Android companion app** (`android/`): installable APK that pairs with the PC over your LAN (Settings ▸ Phone Companion) for synced chats and PC-Whisper voice input — see `android/README.md`

## Quick Start

From the `codebeat/` directory:

```bash
cd /home/mufutumari/Desktop/projects/M1/codebeat
```

### Build

GUI build:

```bash
cmake -S . -B build_gui -DCODEBEAT_BUILD_GUI=ON
cmake --build build_gui -j
```

CLI-only build:

```bash
cmake -S . -B build -DCODEBEAT_BUILD_GUI=OFF
cmake --build build -j
```

### Run

Launchers from the project root:

```bash
./run_gui.sh     # Qt desktop GUI
./train.sh       # Training loop
./repl.sh        # Terminal REPL
```

Or run binaries directly:

```bash
./build_gui/codebeat_gui
./build_gui/codebeat_train
./build_gui/codebeat_repl
```

Autostart after login:

```bash
./install_autostart.sh
```

Remove autostart:

```bash
./uninstall_autostart.sh
```

### Setup Ollama (Local AI)

Ollama must be installed and running:

```bash
ollama serve &
./setup_ollama_models.sh
```

This pulls `llama3`, `deepseek-coder`, `mistral`, and `phi:2.7b`.

Then run Codebeat and in chat type `ai status` to confirm the router is connected.

## Usage

Once running, type commands in chat or the REPL. Examples:

- `status`, `help`, `mode jarvis`, `mode concise`, `mode detailed`
- `local ai explain recursion`, `ai status`, `ai <prompt>`
- `open chrome`, `open vs code`, `open terminal`, `open downloads`, `open <app>`
- `run <shell_command>`, `execute <shell_command>`
- `create folder project-notes`, `create feature branch <name>`
- `check battery`, `show running processes`, `take screenshot`
- `remember: <fact>`, `forget: <fact|temporary notes|preferences|all memory>`, `what do you know about me`
- `remind me daily: <task>`, `reminders status`, `reminders due`, `complete reminder: <task>`
- `learn: <fact>`, `knowledge status`, `plan <goal>`, `brainstorm <topic>`
- `plugin status`, `plugin reload`, `what can you control`
- `voice standby on|off`, `voice standby status`, `voice identity status`
- `voice enroll owner`, `voice enroll trusted`, `voice sample`, `voice status`
- `auth face`, `auth passkey <your-passkey>`
- `ollama status`, `code status`, `code diff summary`, `code recent commits`
- `lock`, `refresh auto on|off`, `volume up|down|mute|unmute`

Tool-use commands (`run`, `execute`) are protected by a confirmation gate when `CODEBEAT_SAFETY_MODE=1`.

## Configuration

Set variables in `.env` at the project root:

| Variable | Default | Description |
|---|---|---|
| `CODEBEAT_SAFETY_MODE` | `1` | Enable (1) / disable (0) all safety guards |
| `CODEBEAT_CONFIRM_RUN` | `1` | Require confirmation before `run <cmd>` |
| `CODEBEAT_CONFIRM_EXECUTE` | `1` | Require confirmation before `execute <cmd>` |
| `CODEBEAT_REQUIRE_AUTH_CRITICAL` | `1` | Require step-up auth for critical commands |
| `CODEBEAT_CRITICAL_PASSKEY` | *(optional)* | Passkey used by `auth passkey` |
| `CODEBEAT_CRITICAL_AUTH_TTL` | `120` | Seconds critical auth remains valid |
| `CODEBEAT_WAKE_ALIASES` | `codebeat,hey codebeat,...` | Comma-separated wake aliases |
| `CODEBEAT_WAKE_WINDOW_SECONDS` | `8` | Seconds after wake to accept a command |
| `CODEBEAT_VOICE_SECONDS` | `5` | Voice capture duration |
| `CODEBEAT_VOICE_STANDBY` | *(unset = on after unlock)* | Continuous wake-word listening: unset/`1` = armed after unlock, `0` = off, `1` also arms immediately at startup |
| `CODEBEAT_VOICE_AUTO_SOURCE` | `0` | Fallback script only: probe all audio sources before recording when `1` |
| `CODEBEAT_PULSE_SOURCE` | `default` | Pulse/PipeWire input source |
| `CODEBEAT_WHISPER_MODEL` | `tiny.en` | Whisper model |
| `CODEBEAT_VOICE_DEBUG` | `0` | Set to `1` for voice diagnostics |
| `CODEBEAT_TTS_ENGINE` | `auto` | `auto`, `piper`, `spd-say`, `espeak-ng`, `espeak` |
| `CODEBEAT_TTS_STYLE` | `warm` | `default`, `calm`, `warm`, `clear`, `broadcast` |
| `CODEBEAT_TTS_RATE` | `165` | Speech rate (80-260) |
| `CODEBEAT_CAMERA_INDEX` | `0` | Webcam index for face enroll/verify |
| `CODEBEAT_FACE_THRESHOLD` | `0.88` | Owner-match strictness |
| `CODEBEAT_OLLAMA_ENABLED` | `0` | Enable Ollama-backed replies |
| `CODEBEAT_OLLAMA_BASE_URL` | `http://localhost:11434` | Ollama API URL |
| `CODEBEAT_OLLAMA_MODEL` | `llama3` | Default Ollama model |
| `CODEBEAT_AI_PROVIDER` | `auto` | `auto`, `ollama`, `openai`, `local` |
| `CODEBEAT_OPENAI_ENABLED` | `0` | Enable OpenAI routing |
| `CODEBEAT_OPENAI_MODEL` | `gpt-4o-mini` | OpenAI model |
| `CODEBEAT_OPENAI_API_KEY` | *(required)* | OpenAI bearer token |
| `CODEBEAT_LOCAL_LLM_COMMAND` | *(optional)* | Custom local LLM command |
| `CODEBEAT_TRAIN_EPOCHS` | *(optional)* | Training epochs |
| `CODEBEAT_TRAIN_LR` | *(optional)* | Learning rate |
| `CODEBEAT_TRAIN_CORPUS` | *(optional)* | Corpus path |

If a wake alias contains an apostrophe (e.g. `dad's son`), wrap the whole `.env` value in double quotes.

## Troubleshooting

**Ollama router not connected**
- Ensure Ollama is running: `ollama serve &`
- Check API: `curl http://localhost:11434/api/tags`
- Pull a model: `ollama pull llama3`

**Face profile missing**
- Enroll once: `./face_auth.sh --enroll`

**Face cannot open camera**
- Set `CODEBEAT_CAMERA_INDEX` to `0`, `1`, or `2` in `.env`

**Voice recognition fails**
- Check microphone: `arecord -l` or `pactl list sinks`
- Verify Whisper: `source .venv/bin/activate && pip show openai-whisper`
- Run `voice status` in chat to see available backends

**GUI won't start (no display)**
- Use the REPL instead: `./build_gui/codebeat_repl`
- Or with virtual display: `xvfb-run ./build_gui/codebeat_gui`

## Project Structure

```
codebeat/
├─ ai/              # Model router & AI backends
├─ background/      # Standby listener daemon
├─ engine/          # ML engine (tensor, autodiff, optimizer, ops)
├─ gui/             # Qt6 GUI shell
├─ memory/          # Persistent memory files
├─ models/          # Model assets
├─ runtime/         # Voice profile & runtime logic
├─ safety/          # Safety & confirmation guards
├─ src/             # Core sources
├─ training/        # Training pipeline
├─ data/            # Corpus, logs, checkpoints, voice profiles
├─ CMakeLists.txt
├─ run_gui.sh, train.sh, repl.sh
├─ face_auth.sh, voice_recognize.sh
└─ .env             # Configuration (create from .env.example)
```

## License

MIT