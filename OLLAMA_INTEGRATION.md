# Ollama Integration Guide for Codebeat

## Current Status ✅

- **Ollama v0.21.2** installed at `/usr/local/bin/ollama`
- **Service Status:** Running (systemd active)
- **API Endpoint:** `http://localhost:11434`
- **Downloaded Models:** `llama3` (being loaded)
- **Configuration:** `.env` fully set up for Ollama

## Why Ollama is Better (for your setup)

| Feature | Ollama | OpenAI API |
|---------|--------|-----------|
| **Cost** | Free (one-time model download) | $$ per token |
| **Privacy** | 100% local, no data sent | Data sent to OpenAI servers |
| **Latency** | Fast (CPU/GPU local) | Network dependent |
| **Always-on** | ✅ Supports your background listener | ⚠️ Requires API keys + internet |
| **Integration** | ✅ Already configured | ⚠️ Needs API key setup |
| **Voice + Local** | ✅ Perfect match for Codebeat always-on | ❌ Cloud-dependent |

**Recommendation:** Ollama is **ideal** for your always-on local assistant architecture with standby listening.

---

## Recommended Model Setup

The router automatically selects models based on task type:

```
┌─ Chat requests (general Q&A)
├─ Model: llama3 (8B parameters)
├─ Speed: Fast (~50 tokens/sec on decent GPU)
└─ Quality: High conversational ability

┌─ Coding tasks ("write code", "fix this bug")
├─ Model: deepseek-coder (6.7B, specialized for code)
├─ Speed: Very fast (~80 tokens/sec)
└─ Quality: Excellent code generation

┌─ Reasoning tasks ("explain", "analyze", "compare")
├─ Model: mistral (7B, strong reasoning)
├─ Speed: Fast (~60 tokens/sec)
└─ Quality: Excellent structured thinking

┌─ Fast responses ("summarize this", "tl;dr")
├─ Model: phi (2.7B, ultra-fast)
├─ Speed: Blazing (~120 tokens/sec)
└─ Quality: Good for summaries & quick answers
```

### Installation Steps

**Option A: Pull all models (recommended)**
```bash
cd ~/Desktop/projects/M1/codebeat

# Pull models sequentially (each ~2-10 GB)
ollama pull llama3
ollama pull deepseek-coder
ollama pull mistral
ollama pull phi:2.7b

# Verify all loaded
ollama list
```

**Option B: One model first (faster start)**
```bash
ollama pull llama3
```
Then add others later when you need them.

**Monitor download progress:**
```bash
# In another terminal, watch disk usage
watch -n 2 'du -sh ~/.ollama/models'
```

---

## Current Codebeat Configuration

### `.env` Settings (Already Active)

```env
# AI Provider routing
CODEBEAT_AI_PROVIDER=auto
CODEBEAT_OLLAMA_ENABLED=1
CODEBEAT_OLLAMA_BASE_URL=http://localhost:11434
CODEBEAT_OLLAMA_MODEL=llama3

# Optional: Override default models per task type
# CODEBEAT_OLLAMA_CODING_MODEL=deepseek-coder
# CODEBEAT_OLLAMA_REASONING_MODEL=mistral
# CODEBEAT_OLLAMA_FAST_MODEL=phi:2.7b
```

### Router Task→Model Mapping

In `ai/model_router.cpp`, the router infers task from keywords:

```cpp
// Examples automatically routed:
"ai write code"          → deepseek-coder (Coding)
"ai explain physics"     → mistral (Reasoning)
"ai summarize this"      → phi:2.7b (Fast)
"ai tell me about"       → llama3 (Chat, default)
"ai what is"             → llama3 (Chat)
```

---

## Testing Your Setup

### 1️⃣ Quick API Test

```bash
# Test llama3 is responding
curl -X POST http://localhost:11434/api/generate \
  -H "Content-Type: application/json" \
  -d '{
    "model": "llama3",
    "prompt": "What is the capital of France?",
    "stream": false
  }' | python3 -m json.tool | grep -A 2 '"response"'
```

**Expected output:**
```json
"response": "The capital of France is Paris.",
```

### 2️⃣ Test Router Task Inference

Once Codebeat is running, in chat type:

```
ai status
```

You should see:
```
✓ Ollama router active
├─ Provider: Ollama
├─ Base URL: http://localhost:11434
├─ Default Model: llama3
├─ Available tasks: Chat, Coding, Reasoning, Fast, Whisper
└─ Status: Ready
```

### 3️⃣ Test Different Task Routes

Try each from the chat interface:

```
ai explain quantum computing          → Routes to mistral (Reasoning)
ai write a python function            → Routes to deepseek-coder (Coding)
ai summarize this text quickly        → Routes to phi (Fast)
ai what are you                        → Routes to llama3 (Chat, default)
```

Check `build/codebeat_gui` output for routing logs showing which model was selected.

### 4️⃣ Check Router Status Programmatically

```bash
# In your codebeat project root
./build_gui/codebeat_gui  # Run the app

# In another terminal, check logs
tail -f ~/.local/share/Codebeat/log.txt 2>/dev/null || echo "Log not available yet"
```

---

## Performance Tuning

### GPU Acceleration (recommended if available)

If you have CUDA/ROCm GPU, Ollama auto-uses it. Verify:

```bash
# Check if Ollama is using GPU
ollama list
# Output shows "GPU:..." line if acceleration is active

# Force GPU on Linux:
export CUDA_VISIBLE_DEVICES=0
ollama serve
```

### Memory Management

For systems with <8GB RAM:

1. **Use smaller models:**
   ```bash
   ollama pull phi:2.7b      # Ultra-compact
   ollama pull neural-chat   # Lightweight
   ```

2. **Offload some layers to CPU:**
   ```bash
   # In ~/.ollama/modelfile (for llama3):
   FROM llama3
   PARAMETER num_gpu 10  # Reduces GPU layers used
   ```

3. **Load models on-demand:** Router only loads models as needed for each task.

---

## Monitoring & Troubleshooting

### Check Ollama Service Health

```bash
# Service status
systemctl status ollama

# Manual restart if needed
systemctl restart ollama

# Watch API responses
watch -n 1 'curl -s http://localhost:11434/api/tags | python3 -m json.tool | head -20'
```

### Debug Model Loading Issues

```bash
# Test direct model invocation
ollama run llama3 "Hello"

# Stream response with status
ollama pull llama3 --verbose

# Check model file integrity
ls -lh ~/.ollama/models/blobs/sha256-*
```

### Router Integration Debugging

Enable verbose logging in `runtime/mainwindow.cpp`:

```cpp
// In ollamaReply():
qDebug() << "Router decision:" << decision.model << "for task:" << decision.task;
```

Then run:
```bash
./build_gui/codebeat_gui 2>&1 | grep "Router decision"
```

---

## Advanced: Custom Model Fine-Tuning

If you want specialized models for your workflows:

```bash
# Create a custom model file
cat > Modelfile << 'EOF'
FROM llama3

PARAMETER temperature 0.7
PARAMETER top_p 0.95
PARAMETER top_k 40

SYSTEM """You are Codebeat, a helpful AI assistant.
You are concise, accurate, and focused.
For coding tasks, always provide executable examples.
For explanations, break down concepts clearly."""
EOF

# Build the custom model
ollama create codebeat-custom -f Modelfile

# Use it in your router config
# Edit ai/model_router.cpp routeForPrompt() to use "codebeat-custom"
```

---

## Command Reference

### Codebeat Chat Commands for Ollama

```
# Router status
ai status
ai router status
model status

# Ask specific task types
ai <prompt>                     # General chat (llama3)
ai write code <request>         # Coding (deepseek-coder)
ai explain <topic>              # Reasoning (mistral)
ai summarize <text> quickly     # Fast response (phi)

# Memory + Ollama  
remember: my preferred language is Python
ai write code <request>         # Router remembers your preference

# Listener + Ollama (background mode)
voice standby on
# Say: "hey codebeat, write a hello world script"
# → Wake detected → Voice transcribed → Routed through model router → Response spoken
```

### CLI Commands

```bash
# Check models available
ollama list

# Pull a model
ollama pull mistral

# Use directly (CLI)
echo "Explain Python decorators" | ollama run llama3

# Memory usage
ollama ps

# Stop a model
ollama stop llama3
```

---

## Next Steps

1. **[Priority 1]** Pull `llama3` and test with `ai status`
2. **[Priority 2]** Pull `deepseek-coder` and test coding routes
3. **[Priority 3]** Add `mistral` and `phi` for full task coverage
4. **[Nice to have]** Set up GPU acceleration if available
5. **[Optional]** Create custom `codebeat-custom` model with system prompt

---

## Why This Setup Rocks 🚀

✅ **Zero cloud dependency** — works offline  
✅ **Instant responses** — no network latency  
✅ **Free** — models downloaded once, then use forever  
✅ **Private** — no data leaves your machine  
✅ **Always-on** — perfect for voice standby listener  
✅ **Task-smart** — router picks right model for the job  
✅ **Customizable** — fine-tune models to your style  

You're all set for a **true local AI assistant** with Codebeat! 🎯
