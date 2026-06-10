# x4sim

Native simulator for the X4 terminal display path. It builds the real firmware terminal modules and runs a local WebSocket server at `ws://localhost:8765`.

## Build

With network access, CMake fetches pinned dependencies automatically:

```sh
cmake -S sim -B build/sim
cmake --build build/sim
```

For offline/local dependency sources, use FetchContent source-dir overrides:

```sh
cmake -S sim -B build/sim \
  -DFETCHCONTENT_SOURCE_DIR_IXWEBSOCKET="/Users/simmy/Work/Personal Projects/xteinkx4/sim-deps/IXWebSocket" \
  -DFETCHCONTENT_SOURCE_DIR_MINIFB="/Users/simmy/Work/Personal Projects/xteinkx4/sim-deps/minifb"
cmake --build build/sim
```

## Run

```sh
./build/sim/x4sim
./build/sim/x4sim --scale 2
```

Then connect unmodified host tools:

```sh
python3 host/send_test_frame.py ws://localhost:8765
python3 host/x4term.py --url ws://localhost:8765
```

Run those from the sibling `x4-term-display` repo.

## Keys

- Up: send `BUTTON_EVENT` scroll up.
- Down: send `BUTTON_EVENT` scroll down.
- R: rotate through the same orientation order as firmware, recompute grid geometry, and disconnect clients.
- F: force a full redraw of the current grid.

## Limitations

- Does not simulate e-ink physics, ghosting, FAST/RED differential behavior, displayWindow alternation, WiFi, power/sleep, or RAM pressure.
- Uses builtin `term_mono_small` only. SD-card fonts are intentionally stubbed out.
- The simulator renders the real 800x480 1bpp framebuffer to a desktop RGB window for inspection.
