# 🚀 Ollama Quick Reference Card

## Installation Complete ✅

Your Ollama integration is ready. **Next: Pull models and test.**

---

## 1️⃣ Pull Models (5-30 min)

```bash
cd ~/Desktop/projects/M1/codebeat

# Automated (recommended)
./setup_ollama_models.sh

# OR Manual (pick one or all)
ollama pull llama3              # General chat (8B)
ollama pull deepseek-coder      # Code tasks (6.7B)
ollama pull mistral             # Reasoning (7B)
ollama pull phi:2.7b            # Fast responses (2.7B)
```

Monitor progress:
```bash
watch -n 2 ollama list
```

---

## 2️⃣ Verify Setup

```bash
./verify_ollama_setup.sh
```

Should show: ✓ Ollama running, ✓ API responding, ✓ Models loaded

---

## 3️⃣ Build & Launch

```bash
cmake -S . -B build_gui -DCODEBEAT_BUILD_GUI=ON
cmake --build build_gui -j2
./build_gui/codebeat_gui
```

---

## 4️⃣ Test in Chat

```
ai status                 → Shows router info
ai write hello world      → Tests coding model (deepseek-coder)
ai explain machine learning → Tests reasoning model (mistral)
ai summarize this quickly → Tests fast model (phi:2.7b)
ai hello                  → Tests chat model (llama3)
```

---

## 📊 Quick Reference

| Command | Purpose |
|---------|---------|
| `ollama list` | Show downloaded models |
| `ollama pull <model>` | Download a model |
| `ollama serve &` | Start Ollama service |
| `ollama stop <model>` | Unload model from RAM |
| `ollama rm <model>` | Delete model entirely |
| `ollama ps` | Show running models |

---

## 🔧 If Something's Wrong

```bash
# Check Ollama service
systemctl status ollama

# Restart it
systemctl restart ollama

# Check API
curl http://localhost:11434/api/tags

# Run full diagnostics
./verify_ollama_setup.sh

# Check models
ollama list
```

---

## 📖 Full Docs

- **OLLAMA_INTEGRATION.md** — Complete guide
- **README.md** — Updated with quick-start
- **setup_ollama_models.sh** — Auto installer
- **verify_ollama_setup.sh** — Diagnostics

---

## ✨ What You Get

✅ Task-aware AI routing (coding → deepseek, chat → llama3, etc.)  
✅ Local, offline operation (100% privacy)  
✅ Fast responses (~100ms start)  
✅ Personal memory integration  
✅ Voice standby listening  
✅ Zero cloud dependencies  

---

## 🎯 Next Immediate Actions

1. Pull models (takes time, do now)
2. Run verify check when done
3. Launch Codebeat and test "ai status"
4. Try different task types

That's it! Enjoy your local AI assistant. 🎉
