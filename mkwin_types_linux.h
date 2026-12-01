// Copyright (c) 2026 Peter Fors
// SPDX-License-Identifier: MIT

// Platform (X11) type definitions for mkwin. Included after mkwin.h. A host that
// needs the native handle types (X11 Window/Display for a GL binding) may include
// this directly; otherwise consumers hold opaque pointers to the mkwin handles.

#ifndef MKWIN_TYPES_LINUX_H
#define MKWIN_TYPES_LINUX_H

#include <X11/Xlib.h>
#include <X11/Xutil.h>
#include <X11/Xatom.h>
#include <X11/Xresource.h>
#include <X11/keysym.h>
#include <X11/cursorfont.h>
#include <X11/extensions/XShm.h>
#include <X11/extensions/sync.h>
#include <X11/extensions/shape.h>
#include <sys/shm.h>
#include <unistd.h>
#include <poll.h>
#include <sys/timerfd.h>

#ifdef MKWIN_OPENGL
#include "mkwin_opengl.h"
#endif

#ifdef MKWIN_FONT
#include <ft2build.h>
#include FT_FREETYPE_H
#include <fontconfig/fontconfig.h>
#endif

#define MKWIN_MAX_WINDOWS   16
#define MKWIN_MAX_POPUPS    8
#define MKWIN_MAX_WAIT_FDS  64
#define MKWIN_DROP_MAX      256
#define MKWIN_DEFERRED_SIZE 64

// Concurrent outgoing INCR clipboard transfers, one per requestor pulling an oversized selection.
#define MKWIN_CLIP_INCR_MAX 8

struct mkwin_selection {
	char *text;
	uint32_t len;
	size_t capacity;
};

// One in-flight INCR send, streamed to one requestor chunk by chunk. data is
// owned (malloc'd) so a later clipboard change can't disturb an active transfer.
struct mkwin_clip_incr {
	Window requestor;
	Atom property;
	Atom type;
	char *data;
	uint32_t len;
	uint32_t offset;
};

struct mkwin_atoms {
	Atom wm_delete;
	Atom wm_protocols;
	Atom net_wm_sync_request;
	Atom net_wm_sync_counter;
	Atom clipboard;
	Atom utf8_string;
	Atom targets;
	Atom incr;
	Atom mkwin_clip_prop;
	Atom net_wm_pid;
	Atom xdnd_aware;
	Atom xdnd_enter;
	Atom xdnd_position;
	Atom xdnd_status;
	Atom xdnd_drop;
	Atom xdnd_finished;
	Atom xdnd_leave;
	Atom xdnd_action_copy;
	Atom xdnd_selection;
	Atom text_uri_list;
};

enum mkwin_resize_state {
	MKWIN_RESIZE_IDLE,
	MKWIN_RESIZE_REQUESTED,
	MKWIN_RESIZE_CONFIGURED,
	MKWIN_RESIZE_PRESENTED,
};

struct mkwin_motif_hints {
	unsigned long flags;
	unsigned long functions;
	unsigned long decorations;
	long input_mode;
	unsigned long status;
};

// An override-redirect overlay (menu/tooltip/dropdown); mkwin owns the X window
// and its shared-memory framebuffer.
struct mkwin_popup {
#ifdef MKWIN_OPENGL
	struct mkwin_gl_surface gl;
#endif
	struct mkwin_window *parent;
	Window xwin;
	XShmSegmentInfo shm;
	XImage *img;
	uint32_t *pixels;
	int32_t x, y, w, h;
};

// An embedded child window for host-managed OpenGL; the host binds a GL context
// via mkwin_glview_handle + mkwin_display.
struct mkwin_glview {
	struct mkwin_window *win;
	Window xwin;
};

#ifdef MKWIN_FONT
struct mkwin_font {
	FT_Library lib;
	FT_Face face;
};
#endif

struct mkwin_framebuffer {
	XShmSegmentInfo shm;
	XImage *img;
	size_t capacity;
	uint32_t *pixels;
	uint64_t pending;
	uint32_t valid;
};

struct mkwin_text_input {
	struct mkwin_text_input *next;
	uint32_t length;
	uint32_t offset;
	uint32_t keysym;
	uint32_t keymod;
	int32_t popup_idx;
	char text[];
};

// The window handle: OS window, framebuffer, DPI scale, per-window event state,
// and owned resources. Display-level handles (dpy/screen/root/visual/colormap/
// depth/atoms/xim) are opened by the first window and copied into every later
// window on the same connection.
struct mkwin_window {
#ifdef MKWIN_OPENGL
	struct mkwin_gl_surface gl;
#endif
	struct mkwin_text_input *input_head;
	struct mkwin_text_input *input_tail;
	Display *dpy;
	Window root;
	Window win;
	int32_t screen;
	GC gc;
	Visual *visual;
	Colormap colormap;
	uint32_t depth;
	struct mkwin_atoms atoms;
	XSyncCounter resize_counter;
	XSyncValue resize_value;
	uint32_t resize_state;
	uint64_t resize_deadline;
	XIM xim;
	XIC xic;

	// Framebuffer (owned).
	struct mkwin_framebuffer buffer;
	uint32_t *pixels;
	int32_t win_w, win_h;
	float scale;

	// Relationship / identity.
	struct mkwin_window *parent;
	uint32_t is_child;
	char app_class[64];
	struct mkwin_host host;

	// Never fired on X11 (no modal move/resize loop); stored for API symmetry.
	void (*modal_frame_cb)(struct mkwin_window *win, void *user);
	void *modal_frame_user;

	// Cursors.
	Cursor cursor_default;
	Cursor cursor_h_resize;
	Cursor cursor_v_resize;
	uint32_t cursor_active;

	// Drag-and-drop (incoming files).
	Window xdnd_source;
	uint32_t xdnd_uri_ok;
	uint32_t drop_enabled;
	char *drop_files[MKWIN_DROP_MAX];
	uint32_t drop_count;

	// Clipboard.
	struct mkwin_selection clipboard;
	struct mkwin_selection primary;
	struct mkwin_clip_incr incr_send[MKWIN_CLIP_INCR_MAX];
	uint32_t incr_send_count;

	// Deferred events destined for this window, queued while another window is
	// the one being polled.
	struct mkwin_event deferred[MKWIN_DEFERRED_SIZE];
	uint32_t deferred_head;
	uint32_t deferred_tail;

	// Override-redirect overlays owned by this window, kept compact so an index
	// is stable for the host to mirror.
	struct mkwin_popup *popups[MKWIN_MAX_POPUPS];
	uint32_t popup_count;
};

#endif // MKWIN_TYPES_LINUX_H
