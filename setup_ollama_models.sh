#!/bin/bash
# setup_ollama_models.sh - Quick model setup for Codebeat router

set -e

OLLAMA_CMD="${OLLAMA_CMD:-ollama}"

# Check if ollama is running
if ! curl -s http://localhost:11434/api/tags > /dev/null 2>&1; then
    echo "❌ Ollama server is not running!"
    echo "   Start it with: ollama serve"
    exit 1
fi

echo "🤖 Setting up Ollama models for Codebeat..."
echo ""

MODELS=("llama3" "deepseek-coder" "mistral" "phi:2.7b")
ALREADY_HAVE=()
TO_PULL=()

# Check which models exist
for model in "${MODELS[@]}"; do
    if $OLLAMA_CMD list | grep -q "^${model}"; then
        ALREADY_HAVE+=("$model")
    else
        TO_PULL+=("$model")
    fi
done

# Display status
if [ ${#ALREADY_HAVE[@]} -gt 0 ]; then
    echo "✅ Already have:"
    for m in "${ALREADY_HAVE[@]}"; do
        echo "   • $m"
    done
    echo ""
fi

if [ ${#TO_PULL[@]} -eq 0 ]; then
    echo "✨ All recommended models are ready!"
    echo ""
    echo "Test the router: cd $(dirname "$0") && ./build_gui/codebeat_gui"
    echo "Then type in chat: ai status"
    exit 0
fi

# Pull missing models
echo "📥 Pulling ${#TO_PULL[@]} model(s)..."
echo "   (This may take 5-30 minutes depending on your internet)"
echo ""

for model in "${TO_PULL[@]}"; do
    echo "⏳ Pulling $model..."
    $OLLAMA_CMD pull "$model"
    echo "✅ $model ready!"
    echo ""
done

echo "🎉 All models loaded successfully!"
echo ""
echo "Router task→model mapping:"
echo "  • Chat (general):  llama3"
echo "  • Coding:          deepseek-coder"
echo "  • Reasoning:       mistral"
echo "  • Fast responses:  phi:2.7b"
echo ""
echo "Test now: ./build_gui/codebeat_gui"
echo "Try: 'ai status' in chat"
