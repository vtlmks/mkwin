# mkwin

A tiny window/platform layer for Linux (X11) and Windows (Win32). It owns the OS
window, a shared-memory framebuffer, DPI scale, and the input/event pump - and
nothing else. No widgets, no layout, no theming, no text layout. You draw 32-bit
pixels into a buffer it hands you and tell it to present.

mkwin was split out of the [mkgui](https://github.com/vtlmks/mkgui) toolkit so
the same window layer can back both mkgui *and* bespoke programs that do their
own rendering - a skinned media player, a demo, a tool - without dragging a whole
widget toolkit along. mkgui consumes mkwin as a submodule; a standalone program
consumes it the same way.

## Scope

**What it does:** create/destroy top-level and transient windows, hand you a
software framebuffer sized to the window, present it (XShm / GDI DIB), pump input
as neutral events you pull, and cover the platform-specific plumbing around it -
DPI scaling, window geometry and min-size, undecorated and arbitrarily *shaped*
windows, cursors, class/icon hints, override-redirect popups (menus/tooltips),
clipboard (including the X11 INCR protocol for large selections), file
drag-and-drop, a monotonic clock, and two opt-in modules (glyph rasterization,
embedded OpenGL child windows).

**What it deliberately does not do:** anything above the pixel. No drawing
primitives, no fonts-as-text, no widgets, no layout, no event *meaning*. mkwin
never calls back into your logic; it hands you input and a buffer and gets out of
the way.

## Platforms and dependencies

| | Linux | Windows |
|---|---|---|
| Windowing / present | Xlib + XShm | Win32 + GDI DIB |
| Required libs | `-lX11 -lXext` | `-lgdi32` |
| `MKWIN_FONT` (optional) | FreeType2 + fontconfig | GDI (no extra lib) |
| `MKWIN_GLVIEW` (optional) | GLX child window (host links `-lGL`) | WGL child window (host links `-lopengl32`) |

C99. Single translation unit.

## Consuming it

mkwin is **source-level and single-TU**. Your program includes the header for the
API and includes the platform `.c` exactly once into its own translation unit:

```c
#include "mkwin.h"
#ifdef _WIN32
#include "mkwin_win32.c"
#else
#include "mkwin_linux.c"
#endif
```

`MKWIN_API` is `static` by default, so everything folds into your unity build with
no exported symbols. Define `MKWIN_LIBRARY` to build mkwin as a standalone object
with external linkage instead.

The two optional modules are off unless you ask:

- `-DMKWIN_FONT` compiles the glyph-rasterization primitive (FreeType on Linux,
  GDI on Windows). A program with its own bitmap font leaves it undefined.
- `-DMKWIN_GLVIEW` compiles the embedded-OpenGL child-window support.

### As a submodule

```bash
git submodule add https://github.com/vtlmks/mkwin.git mkwin
```

then build with `-Imkwin` so the `#include`s resolve.

### Ownership model

mkwin owns the framebuffer, dimensions and DPI scale, but a host reads them every
frame. Rather than route every read through an accessor, you may hand `mkwin_open`
the addresses of your own fields via `struct mkwin_host`; mkwin writes through
them whenever a value changes (open, resize, DPI change, buffer acquisition). Pass a zeroed struct (or
`NULL`) to use the accessors (`mkwin_framebuffer`, `mkwin_size`, `mkwin_scale`)
exclusively - they are always valid.

On Linux, `mkwin_begin_frame()` retains one XShm image and waits for outstanding presentation reads before drawing into it again. It refreshes the published pixel pointer and returns zero for undefined contents after creation or resize, or one for retained contents. Redraw fully when the age is zero; partial redraws otherwise update the retained image directly. `mkwin_present()` and `mkwin_present_region()` submit asynchronously. On Windows, acquisition retains the DIB and returns age one.

Define `MKWIN_OPENGL` and link `-lGL` on Linux or `-lopengl32` on Windows to include the OpenGL presenter and select it by default. `MKWIN_PRESENT=software` selects XShm/GDI; builds without `MKWIN_OPENGL` also use XShm/GDI. The presenter owns ordinary CPU framebuffers and GLX/WGL contexts for windows and popups, uploads damaged regions into retained textures at flush, and restores the caller's GL context after each operation. Call `mkwin_flush()` after all `mkwin_present()`/`mkwin_present_region()` calls for a frame: it uploads the recorded damage, draws the texture and swaps once. CPU pixels remain in use until that call returns. Acquisition returns zero after creation/resize and one otherwise. `mkwin_sync()` commits pending frames and waits for GPU processing, including live popups, without waiting for compositor display or scanout.

`MKWIN_OPENGL_PRESENT` in the window creation flags explicitly requests the OpenGL presenter. A host renderer can draw into the retained texture in the presentation context and mark `gpu_frame` to skip CPU pixel uploads for that frame. The host must finish its drawing, restore presentation GL state, and release its context binding before flushing presentation. mkgui uses this path for `MKGUI_RENDER=gpu`.

The default swap interval is zero to avoid a refresh wait during resize; set `MKWIN_SWAP_INTERVAL=1` for synchronized swaps. Full-frame uploads use a pixel-unpack buffer with orphaned storage; `MKWIN_GL_UPLOAD=direct` selects client-memory uploads instead. Partial uploads use client memory in either mode. The presenter requires OpenGL 3.3 core. GLX/WGL explicitly request that profile, and presentation uses a shader and fullscreen triangle.

Under Wine, the first swap after a resize realizes the new native drawable extent. The presenter redraws after that swap so the resized frame covers the complete client area; ordinary frames and native Windows retain one swap. Wine uses swap interval zero even when `MKWIN_SWAP_INTERVAL=1` is requested, because synchronized swaps display the preceding frame on these surfaces. The override emits a diagnostic.

On X11, managed windows advertise `_NET_WM_SYNC_REQUEST` and an XSync counter. Resize acknowledgments follow presentation of the matching repaint, including completion of GL rendering. This lets the window manager keep its resize frame and the client image together. Ordinary frames do not wait for the GPU through this protocol.

If a sync request has no following configure event for 16 ms, the event pump queries the current drawable geometry and requests a repaint. This handles Xfwm resize reversals that return to the already applied size and produce no configure event. Queued events are processed first; the counter advances after the recovered repaint is presented.

Set `MKWIN_RESIZE_LOG=/tmp/mkgui-resize.log` to append an X11 resize trace. It records monotonic timestamps, window IDs, minimum sizes, sync requests, configure events, presentation, acknowledgments, and the active GL path. Logging is disabled when the variable is unset.

## Minimal example

```c
#include "mkwin.h"
#include "mkwin_linux.c"   // once, in this TU (mkwin_win32.c on Windows)

int main(void) {
	uint32_t *fb;
	int32_t   w, h;
	float     scale;
	struct mkwin_host host = { &fb, &w, &h, &scale };

	struct mkwin_window *win = mkwin_open(NULL, "mkwin", 800, 600, 0, "mkwin-example", &host);
	if(!win) {
		return 1;
	}
	mkwin_map(win);

	uint32_t running = 1;
	while(running) {
		mkwin_wait(win, -1);            // block until there is input
		struct mkwin_event ev;
		while(mkwin_poll(win, &ev)) {
			if(ev.type == MKWIN_EV_CLOSE) {
				running = 0;
			}
			// fb / w / h are already up to date after MKWIN_EV_RESIZE
		}

		mkwin_begin_frame(win);

		for(int32_t i = 0; i < w * h; ++i) {
			fb[i] = 0x00204060;         // one 0x00RRGGBB pixel per element
		}
		mkwin_present(win);
	}

	mkwin_destroy(win);
	return 0;
}
```

Build it (Linux, as a standalone object):

```bash
gcc -std=c99 -O2 -DMKWIN_LIBRARY example.c -o example -lX11 -lXext
```

## Documentation

Full API reference: [documentation/doc.md](documentation/doc.md).

## License

MIT. See [LICENSE](LICENSE). Copyright (c) 2026 Peter Fors.
