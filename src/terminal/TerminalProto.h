#pragma once

class GfxRenderer;
class MappedInputManager;

// Phase 0 hardware de-risk entry point. Renders a static terminal test grid in
// two candidate monospace cell sizes (BIG ~80x21, SMALL ~100x30), lets the
// Confirm button toggle between them, and measures full-buffer vs windowed
// (displayWindow) refresh timing. NEVER RETURNS. Defined only under
// -DTERMINAL_DISPLAY_MODE (the .cpp body is fully guarded).
void terminalProtoRun(GfxRenderer& renderer, MappedInputManager& input);
