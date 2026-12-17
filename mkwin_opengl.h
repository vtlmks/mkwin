// Copyright (c) 2026 Peter Fors
// SPDX-License-Identifier: MIT

#ifndef MKWIN_OPENGL_H
#define MKWIN_OPENGL_H

#include <GL/gl.h>
#include <GL/glext.h>

#ifdef _WIN32
#include <GL/wglext.h>
#else
#include <GL/glx.h>
#endif

struct mkwin_gl_damage_rect {
	int32_t x, y, width, height;
};

struct mkwin_gl_surface {
#ifdef _WIN32
	HWND window;
	HDC dc;
	HGLRC context;
	uint32_t resize_swap;
	int32_t present_w, present_h;
#else
	Display *display;
	Window window;
	GLXContext context;
#endif
	GLuint texture;
	GLuint upload_buffer;
	GLuint present_program;
	GLuint present_array;
	PFNGLUSEPROGRAMPROC use_program;
	PFNGLDELETEPROGRAMPROC delete_program;
	PFNGLBINDVERTEXARRAYPROC bind_vertex_array;
	PFNGLDELETEVERTEXARRAYSPROC delete_vertex_arrays;
	PFNGLGENBUFFERSPROC gen_buffers;
	PFNGLDELETEBUFFERSPROC delete_buffers;
	PFNGLBINDBUFFERPROC bind_buffer;
	PFNGLBUFFERDATAPROC buffer_data;
	GLint maximum_size;
	GLint version_major, version_minor, profile;
	int32_t texture_w, texture_h;
	int32_t width, height;
	uint32_t *pixels;
	size_t capacity;
	uint32_t valid;
	uint32_t gpu_frame;
	uint32_t damage_count;
	struct mkwin_gl_damage_rect damage[64];
#ifndef _WIN32
	uint8_t software_glx;
	uint8_t resize_pending;
#endif
};

struct mkwin_gl_binding {
#ifdef _WIN32
	HDC dc;
	HGLRC context;
#else
	Display *display;
	GLXDrawable draw;
	GLXDrawable read;
	GLXContext context;
#endif
};

#endif
