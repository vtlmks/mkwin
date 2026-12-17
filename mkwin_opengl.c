// Copyright (c) 2026 Peter Fors
// SPDX-License-Identifier: MIT

// [=]===^=[ mkwin_gl_proc ]==================================================================[=]
static void *mkwin_gl_proc(char *name) {
#ifdef _WIN32
	PROC address = wglGetProcAddress(name);

	if(address == (PROC)1 || address == (PROC)2 || address == (PROC)3 || address == (PROC)-1) {
		return NULL;

	}

	return (void *)address;
#else
	return (void *)glXGetProcAddressARB((GLubyte *)name);
#endif
}

// [=]===^=[ mkwin_gl_bind ]==================================================================[=]
static uint32_t mkwin_gl_bind(struct mkwin_gl_surface *surface, struct mkwin_gl_binding *previous) {
#ifdef _WIN32
	previous->dc = wglGetCurrentDC();
	previous->context = wglGetCurrentContext();
	return wglMakeCurrent(surface->dc, surface->context) != 0;
#else
	previous->display = glXGetCurrentDisplay();
	previous->draw = glXGetCurrentDrawable();
	previous->read = glXGetCurrentReadDrawable();
	previous->context = glXGetCurrentContext();
	return glXMakeCurrent(surface->display, surface->window, surface->context) != 0;
#endif
}

// [=]===^=[ mkwin_gl_restore ]===============================================================[=]
static void mkwin_gl_restore(struct mkwin_gl_surface *surface, struct mkwin_gl_binding *previous) {
#ifdef _WIN32
	wglMakeCurrent(previous->dc, previous->context);
#else
	if(previous->context) {
		glXMakeContextCurrent(previous->display, previous->draw, previous->read, previous->context);

	} else {
		glXMakeCurrent(surface->display, None, NULL);

	}
#endif
}

// [=]===^=[ mkwin_gl_resize ]================================================================[=]
static uint32_t mkwin_gl_resize(struct mkwin_gl_surface *surface, int32_t width, int32_t height) {
	if(width <= 0 || height <= 0 || width > surface->maximum_size || height > surface->maximum_size) {
		fprintf(stderr, "mkwin: OpenGL framebuffer size %dx%d exceeds texture limit %d\n", width, height, surface->maximum_size);
		return 0;

	}

	size_t bytes = (size_t)width * (size_t)height * sizeof(*surface->pixels);

	if(bytes > surface->capacity) {
		size_t capacity = bytes + bytes / 2;
		uint32_t *pixels = realloc(surface->pixels, capacity);

		if(pixels) {
			surface->pixels = pixels;
			surface->capacity = capacity;

		} else {
			fprintf(stderr, "mkwin: cannot allocate OpenGL framebuffer\n");
			return 0;

		}
	}

#ifndef _WIN32
	if(surface->software_glx && surface->width && (surface->width != width || surface->height != height)) {
		surface->resize_pending = 1;

	}
#endif

	memset(surface->pixels, 0, bytes);
	surface->width = width;
	surface->height = height;
	surface->valid = 0;
	surface->damage_count = 0;
	return 1;

}

// [=]===^=[ mkwin_gl_shader ]================================================================[=]
static GLuint mkwin_gl_shader(GLenum type, char *source) {
	PFNGLCREATESHADERPROC create_shader = (PFNGLCREATESHADERPROC)mkwin_gl_proc("glCreateShader");
	PFNGLSHADERSOURCEPROC shader_source = (PFNGLSHADERSOURCEPROC)mkwin_gl_proc("glShaderSource");
	PFNGLCOMPILESHADERPROC compile_shader = (PFNGLCOMPILESHADERPROC)mkwin_gl_proc("glCompileShader");
	PFNGLGETSHADERIVPROC get_shader = (PFNGLGETSHADERIVPROC)mkwin_gl_proc("glGetShaderiv");
	PFNGLGETSHADERINFOLOGPROC shader_log = (PFNGLGETSHADERINFOLOGPROC)mkwin_gl_proc("glGetShaderInfoLog");
	PFNGLDELETESHADERPROC delete_shader = (PFNGLDELETESHADERPROC)mkwin_gl_proc("glDeleteShader");

	GLuint shader = create_shader(type);

	if(shader) {
		const char *text = source;
		GLint compiled = 0;

		shader_source(shader, 1, &text, NULL);
		compile_shader(shader);
		get_shader(shader, GL_COMPILE_STATUS, &compiled);

		if(compiled) {
			return shader;

		}

		char log[4096];

		shader_log(shader, sizeof(log), NULL, log);
		fprintf(stderr, "mkwin: presentation shader compilation failed: %s\n", log);
		delete_shader(shader);

	}

	return 0;

}

// [=]===^=[ mkwin_gl_initialize ]============================================================[=]
static uint32_t mkwin_gl_initialize(struct mkwin_gl_surface *surface, int32_t width, int32_t height) {
	struct mkwin_gl_binding previous;

	if(mkwin_gl_bind(surface, &previous)) {
		glGetIntegerv(GL_MAJOR_VERSION, &surface->version_major);
		glGetIntegerv(GL_MINOR_VERSION, &surface->version_minor);
		glGetIntegerv(GL_CONTEXT_PROFILE_MASK, &surface->profile);

		if((surface->version_major > 3 || (surface->version_major == 3 && surface->version_minor >= 3)) && (surface->profile & GL_CONTEXT_CORE_PROFILE_BIT)) {
			glGetIntegerv(GL_MAX_TEXTURE_SIZE, &surface->maximum_size);
			glGenTextures(1, &surface->texture);
			glBindTexture(GL_TEXTURE_2D, surface->texture);
			glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
			glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
			glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
			glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
			glDisable(GL_DITHER);
			surface->gen_buffers = (PFNGLGENBUFFERSPROC)mkwin_gl_proc("glGenBuffers");
			surface->delete_buffers = (PFNGLDELETEBUFFERSPROC)mkwin_gl_proc("glDeleteBuffers");
			surface->bind_buffer = (PFNGLBINDBUFFERPROC)mkwin_gl_proc("glBindBuffer");
			surface->buffer_data = (PFNGLBUFFERDATAPROC)mkwin_gl_proc("glBufferData");

			char *upload = getenv("MKWIN_GL_UPLOAD");

			if(surface->gen_buffers && surface->delete_buffers && surface->bind_buffer && surface->buffer_data && (!upload || strcmp(upload, "direct") != 0)) {
				surface->gen_buffers(1, &surface->upload_buffer);

			}

			surface->use_program = (PFNGLUSEPROGRAMPROC)mkwin_gl_proc("glUseProgram");
			surface->delete_program = (PFNGLDELETEPROGRAMPROC)mkwin_gl_proc("glDeleteProgram");
			surface->bind_vertex_array = (PFNGLBINDVERTEXARRAYPROC)mkwin_gl_proc("glBindVertexArray");
			surface->delete_vertex_arrays = (PFNGLDELETEVERTEXARRAYSPROC)mkwin_gl_proc("glDeleteVertexArrays");
			PFNGLGENVERTEXARRAYSPROC gen_vertex_arrays = (PFNGLGENVERTEXARRAYSPROC)mkwin_gl_proc("glGenVertexArrays");
			PFNGLCREATEPROGRAMPROC create_program = (PFNGLCREATEPROGRAMPROC)mkwin_gl_proc("glCreateProgram");
			PFNGLATTACHSHADERPROC attach_shader = (PFNGLATTACHSHADERPROC)mkwin_gl_proc("glAttachShader");
			PFNGLLINKPROGRAMPROC link_program = (PFNGLLINKPROGRAMPROC)mkwin_gl_proc("glLinkProgram");
			PFNGLGETPROGRAMIVPROC get_program = (PFNGLGETPROGRAMIVPROC)mkwin_gl_proc("glGetProgramiv");
			PFNGLGETPROGRAMINFOLOGPROC program_log = (PFNGLGETPROGRAMINFOLOGPROC)mkwin_gl_proc("glGetProgramInfoLog");
			PFNGLDELETESHADERPROC delete_shader = (PFNGLDELETESHADERPROC)mkwin_gl_proc("glDeleteShader");

			GLuint vertex = mkwin_gl_shader(GL_VERTEX_SHADER, "#version 330 core\n out vec2 uv; void main() { vec2 p = vec2((gl_VertexID << 1) & 2, gl_VertexID & 2); uv = vec2(p.x, 1.0 - p.y); gl_Position = vec4(p * 2.0 - 1.0, 0.0, 1.0); }");

			if(vertex) {
				GLuint fragment = mkwin_gl_shader(GL_FRAGMENT_SHADER, "#version 330 core\n uniform sampler2D image; in vec2 uv; out vec4 pixel; void main() { pixel = texture(image, uv); }");

				if(fragment) {
					surface->present_program = create_program();

					if(surface->present_program) {
						GLint linked = 0;

						attach_shader(surface->present_program, vertex);
						attach_shader(surface->present_program, fragment);
						link_program(surface->present_program);
						get_program(surface->present_program, GL_LINK_STATUS, &linked);

						if(linked) {
							gen_vertex_arrays(1, &surface->present_array);

						} else {
							char log[4096];

							program_log(surface->present_program, sizeof(log), NULL, log);
							fprintf(stderr, "mkwin: presentation program link failed: %s\n", log);

						}
					}

					delete_shader(fragment);

				}

				delete_shader(vertex);

			}

			char *interval_env = getenv("MKWIN_SWAP_INTERVAL");
			int32_t interval = interval_env && strcmp(interval_env, "1") == 0 ? 1 : 0;
#ifdef _WIN32
			if(surface->resize_swap && interval) {
				fprintf(stderr, "mkwin: Wine synchronized swaps display stale frames; selecting swap interval zero\n");
				interval = 0;

			}

			const char *(WINAPI *get_extensions)(HDC) = (const char *(WINAPI *)(HDC))(void *)wglGetProcAddress("wglGetExtensionsStringARB");
			BOOL (WINAPI *swap_interval)(int) = (BOOL (WINAPI *)(int))(void *)wglGetProcAddress("wglSwapIntervalEXT");

			if(get_extensions && swap_interval && strstr(get_extensions(surface->dc), "WGL_EXT_swap_control")) {
				swap_interval(interval);

			}
#else
			char *extensions = (char *)glXQueryExtensionsString(surface->display, DefaultScreen(surface->display));
			PFNGLXQUERYCURRENTRENDERERINTEGERMESAPROC query = (PFNGLXQUERYCURRENTRENDERERINTEGERMESAPROC)mkwin_gl_proc("glXQueryCurrentRendererIntegerMESA");
			unsigned int accelerated;
			surface->software_glx = strstr(extensions, "GLX_MESA_query_renderer") && query && query(GLX_RENDERER_ACCELERATED_MESA, &accelerated) && !accelerated;

			PFNGLXSWAPINTERVALEXTPROC swap_interval = (PFNGLXSWAPINTERVALEXTPROC)glXGetProcAddressARB((GLubyte *)"glXSwapIntervalEXT");

			if(swap_interval && strstr(extensions, "GLX_EXT_swap_control")) {
				swap_interval(surface->display, surface->window, interval);

			}
#endif

			if(surface->texture && surface->present_program && surface->present_array && glGetError() == GL_NO_ERROR) {
				if(mkwin_gl_resize(surface, width, height)) {
					mkwin_gl_restore(surface, &previous);
					return 1;

				}
			} else {
				fprintf(stderr, "mkwin: cannot initialize OpenGL texture\n");

			}

			glDeleteTextures(1, &surface->texture);
			surface->delete_vertex_arrays(1, &surface->present_array);
			surface->delete_program(surface->present_program);

			if(surface->upload_buffer) {
				surface->delete_buffers(1, &surface->upload_buffer);
				surface->upload_buffer = 0;

			}

			surface->texture = 0;

		} else {
			fprintf(stderr, "mkwin: OpenGL presentation requires OpenGL 3.3 core\n");

		}

		mkwin_gl_restore(surface, &previous);

	} else {
		fprintf(stderr, "mkwin: cannot bind OpenGL presentation context\n");

	}

	return 0;

}

// [=]===^=[ mkwin_gl_create ]================================================================[=]
static uint32_t mkwin_gl_create(struct mkwin_gl_surface *surface, int32_t width, int32_t height) {
#ifdef _WIN32
	surface->resize_swap = GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "wine_get_version") != NULL;
	surface->dc = GetDC(surface->window);

	if(surface->dc) {
		PIXELFORMATDESCRIPTOR format = { .nSize = sizeof(format), .nVersion = 1, .dwFlags = PFD_DRAW_TO_WINDOW | PFD_SUPPORT_OPENGL | PFD_DOUBLEBUFFER, .iPixelType = PFD_TYPE_RGBA, .cColorBits = 32, .cAlphaBits = 8 };
		int index = ChoosePixelFormat(surface->dc, &format);

		if(index && SetPixelFormat(surface->dc, index, &format)) {
			surface->context = wglCreateContext(surface->dc);

			if(surface->context) {
				HGLRC bootstrap = surface->context;

				struct mkwin_gl_binding previous;

				if(mkwin_gl_bind(surface, &previous)) {
					PFNWGLCREATECONTEXTATTRIBSARBPROC create_context = (PFNWGLCREATECONTEXTATTRIBSARBPROC)mkwin_gl_proc("wglCreateContextAttribsARB");
					int attributes[] = { WGL_CONTEXT_MAJOR_VERSION_ARB, 3, WGL_CONTEXT_MINOR_VERSION_ARB, 3, WGL_CONTEXT_PROFILE_MASK_ARB, WGL_CONTEXT_CORE_PROFILE_BIT_ARB, 0 };
					HGLRC context = create_context ? create_context(surface->dc, NULL, attributes) : NULL;
					mkwin_gl_restore(surface, &previous);
					surface->context = context;

				} else {
					surface->context = NULL;

				}

				wglDeleteContext(bootstrap);

				if(surface->context && mkwin_gl_initialize(surface, width, height)) {
					return 1;

				}

				if(surface->context) {
					wglDeleteContext(surface->context);
					surface->context = NULL;

				}
			} else {
				fprintf(stderr, "mkwin: cannot create WGL presentation context\n");

			}
		} else {
			fprintf(stderr, "mkwin: cannot set OpenGL pixel format\n");

		}

		ReleaseDC(surface->window, surface->dc);
		surface->dc = NULL;

	} else {
		fprintf(stderr, "mkwin: cannot acquire OpenGL window DC\n");

	}
#else
	XWindowAttributes attributes;
	XGetWindowAttributes(surface->display, surface->window, &attributes);
	XVisualInfo match = { .visualid = XVisualIDFromVisual(attributes.visual) };

	int count;

	XVisualInfo *visual = XGetVisualInfo(surface->display, VisualIDMask, &match, &count);

	if(visual) {
		PFNGLXCREATECONTEXTATTRIBSARBPROC create_context = (PFNGLXCREATECONTEXTATTRIBSARBPROC)mkwin_gl_proc("glXCreateContextAttribsARB");
		int context_attributes[] = { GLX_CONTEXT_MAJOR_VERSION_ARB, 3, GLX_CONTEXT_MINOR_VERSION_ARB, 3, GLX_CONTEXT_PROFILE_MASK_ARB, GLX_CONTEXT_CORE_PROFILE_BIT_ARB, None };
		int config_count = 0;

		GLXFBConfig *configs = glXGetFBConfigs(surface->display, DefaultScreen(surface->display), &config_count);

		if(configs) {
			for(uint32_t i = 0; i < (uint32_t)config_count; ++i) {
				int visual_id = 0;
				int double_buffer = 0;
				glXGetFBConfigAttrib(surface->display, configs[i], GLX_VISUAL_ID, &visual_id);
				glXGetFBConfigAttrib(surface->display, configs[i], GLX_DOUBLEBUFFER, &double_buffer);

				if((VisualID)(uint32_t)visual_id == visual->visualid && double_buffer && create_context) {
					surface->context = create_context(surface->display, configs[i], NULL, True, context_attributes);
					break;

				}
			}

			XFree(configs);

		}

		XFree(visual);

		if(surface->context) {
			if(mkwin_gl_initialize(surface, width, height)) {
				return 1;

			}

			glXDestroyContext(surface->display, surface->context);
			surface->context = NULL;

		} else {
			fprintf(stderr, "mkwin: cannot create GLX presentation context\n");

		}
	} else {
		fprintf(stderr, "mkwin: cannot query OpenGL window visual\n");

	}
#endif

	return 0;

}

// [=]===^=[ mkwin_gl_destroy ]===============================================================[=]
static void mkwin_gl_destroy(struct mkwin_gl_surface *surface) {
	if(surface->context) {
		struct mkwin_gl_binding previous;

		if(mkwin_gl_bind(surface, &previous)) {
			glDeleteTextures(1, &surface->texture);
			surface->delete_vertex_arrays(1, &surface->present_array);
			surface->delete_program(surface->present_program);

			if(surface->upload_buffer) {
				surface->delete_buffers(1, &surface->upload_buffer);

			}

			if(previous.context == surface->context) {
				memset(&previous, 0, sizeof(previous));

			}

			mkwin_gl_restore(surface, &previous);

		}
#ifdef _WIN32
		wglDeleteContext(surface->context);
		ReleaseDC(surface->window, surface->dc);
#else
		glXDestroyContext(surface->display, surface->context);
#endif
	}

	free(surface->pixels);
	memset(surface, 0, sizeof(*surface));

}

// [=]===^=[ mkwin_gl_damage ]================================================================[=]
static void mkwin_gl_damage(struct mkwin_gl_surface *surface, int32_t x, int32_t y, int32_t width, int32_t height) {
	if(surface->damage_count == 64 || (x == 0 && y == 0 && width == surface->width && height == surface->height)) {
		surface->damage[0] = (struct mkwin_gl_damage_rect){ 0, 0, surface->width, surface->height };
		surface->damage_count = 1;

	} else {
		surface->damage[surface->damage_count++] = (struct mkwin_gl_damage_rect){ x, y, width, height };

	}
}

// [=]===^=[ mkwin_gl_flush ]=================================================================[=]
static void mkwin_gl_flush(struct mkwin_gl_surface *surface) {
	if(surface->damage_count) {
		uint32_t draws = 1;
#ifdef _WIN32
		if(surface->resize_swap && surface->present_w && (surface->present_w != surface->width || surface->present_h != surface->height)) { // NOTE(peter): Wine applies drawable resize at the first swap.
			draws = 2;

		}
#endif

		for(uint32_t draw = 0; draw < draws; ++draw) {
			struct mkwin_gl_binding previous;

			if(mkwin_gl_bind(surface, &previous)) {
#ifndef _WIN32
				if(surface->resize_pending) {
					glXSwapBuffers(surface->display, surface->window); // NOTE(peter): Mesa software GLX updates the drawable dimensions on swap.
					surface->resize_pending = 0;

				}
#endif
				glBindTexture(GL_TEXTURE_2D, surface->texture);

				if(surface->texture_w != surface->width || surface->texture_h != surface->height) {
					glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, surface->width, surface->height, 0, GL_BGRA, GL_UNSIGNED_BYTE, NULL);
					surface->texture_w = surface->width;
					surface->texture_h = surface->height;
					surface->damage[0] = (struct mkwin_gl_damage_rect){ 0, 0, surface->width, surface->height };
					surface->damage_count = 1;

				}

				for(uint32_t i = 0; !surface->gpu_frame && i < surface->damage_count; ++i) {
					struct mkwin_gl_damage_rect *rect = &surface->damage[i];
					int32_t x = rect->x;
					int32_t y = rect->y;
					int32_t width = rect->width;
					int32_t height = rect->height;

					if(surface->upload_buffer && x == 0 && y == 0 && width == surface->width && height == surface->height) {
						surface->bind_buffer(GL_PIXEL_UNPACK_BUFFER, surface->upload_buffer);
						surface->buffer_data(GL_PIXEL_UNPACK_BUFFER, (GLsizeiptr)((size_t)width * (size_t)height * sizeof(*surface->pixels)), surface->pixels, GL_STREAM_DRAW);
						glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, width, height, GL_BGRA, GL_UNSIGNED_BYTE, NULL);
						surface->bind_buffer(GL_PIXEL_UNPACK_BUFFER, 0);

					} else {
						glPixelStorei(GL_UNPACK_ROW_LENGTH, surface->width);
						glTexSubImage2D(GL_TEXTURE_2D, 0, x, y, width, height, GL_BGRA, GL_UNSIGNED_BYTE, surface->pixels + (size_t)y * (size_t)surface->width + (size_t)x);
						glPixelStorei(GL_UNPACK_ROW_LENGTH, 0);

					}
				}

				glViewport(0, 0, surface->width, surface->height);
				glBindTexture(GL_TEXTURE_2D, surface->texture);
				surface->use_program(surface->present_program);
				surface->bind_vertex_array(surface->present_array);
				glDrawArrays(GL_TRIANGLES, 0, 3);
				surface->bind_vertex_array(0);
				surface->use_program(0);
#ifdef _WIN32
				if(!SwapBuffers(surface->dc)) {
					fprintf(stderr, "mkwin: SwapBuffers failed: %lu\n", GetLastError());

				}
#else
				glXSwapBuffers(surface->display, surface->window);
#endif

				surface->damage_count = 0;

				if(draw + 1 < draws) {
					glFinish();

				}

				mkwin_gl_restore(surface, &previous);
#ifdef _WIN32
				surface->present_w = surface->width;
				surface->present_h = surface->height;
#endif
			} else {
				fprintf(stderr, "mkwin: cannot bind OpenGL swap context\n");

			}
		}
	}
}

// [=]===^=[ mkwin_gl_finish ]================================================================[=]
static void mkwin_gl_finish(struct mkwin_gl_surface *surface) {
	if(surface->context) {
		struct mkwin_gl_binding previous;

		mkwin_gl_flush(surface);

		if(mkwin_gl_bind(surface, &previous)) {
			glFinish();
			mkwin_gl_restore(surface, &previous);

		}
	}
}
