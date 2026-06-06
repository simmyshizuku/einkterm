#pragma once

class GfxRenderer;
class MappedInputManager;

// Terminal display prototype entry point. In Phase 1 this connects to saved
// WiFi, starts a WebSocket server, accepts HELLO/FULL_GRID binary frames, and
// renders the received cell grid. NEVER RETURNS. Defined only under
// -DTERMINAL_DISPLAY_MODE (the .cpp body is fully guarded).
void terminalProtoRun(GfxRenderer& renderer, MappedInputManager& input);
