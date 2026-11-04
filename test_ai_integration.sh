#!/bin/bash
echo "=== AI Integration Test ==="
echo ""

echo "1. Testing Ollama API..."
curl -s http://localhost:11434/api/tags | grep -q "llama3" && echo "   ✓ Ollama API responding" || echo "   ❌ Ollama not responding"

echo ""
echo "2. Testing AI query via curl..."
RESPONSE=$(curl -s -X POST http://localhost:11434/api/chat \
  -H "Content-Type: application/json" \
  -d '{"model":"llama3","messages":[{"role":"system","content":"You are Codebeat."},{"role":"user","content":"Hello"}],"stream":false}')
echo "$RESPONSE" | grep -q "Hello" && echo "   ✓ AI responds" || echo "   ❌ AI not responding"

echo ""
echo "3. Checking if codebeat_gui can run..."
timeout 3 ./build_gui/codebeat_gui 2>&1 > /tmp/gui_test.log &
sleep 2
pkill -f codebeat_gui 2>/dev/null
if grep -q "ModelRouter" /tmp/gui_test.log 2>/dev/null; then
    echo "   ✓ GUI loads ModelRouter"
else
    echo "   ⚠ Need to check GUI startup (run manually to see debug)"
fi

echo ""
echo "=== Test Complete ==="
echo ""
echo "If both Ollama tests passed, AI should work."
echo "Run: ./build_gui/codebeat_gui"
echo "Then click chat and type: 'Hello'"
