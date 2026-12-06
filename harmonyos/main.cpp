//  GDS3D, a program for viewing GDSII files in 3D.
//  Created by Jasper Velner and Michiel Soer, IC-Design Group, University of Twente: http://icd.el.utwente.nl
//
//  Copyright (C) 2026 Bertrand Pigeard
//  Copyright (C) 2012 IC-Design Group, University of Twente.
//
//  Based on gds2pov by Roger Light, http://atchoo.org/gds2pov/ / https://github.com/ralight/gds2pov
//  Copyright (C) 2004-2008 by Roger Light
//
//  This program is free software; you can redistribute it and/or
//  modify it under the terms of the GNU Lesser General Public
//  License as published by the Free Software Foundation; either
//  version 2.1 of the License, or (at your option) any later version.
//  
//  This program is distributed in the hope that it will be useful,
//  but WITHOUT ANY WARRANTY; without even the implied warranty of
//  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
//  Lesser General Public License for more details.
//  
//  You should have received a copy of the GNU Lesser General Public
//  License along with this program; if not, write to the Free Software
//  Foundation, Inc., 51 Franklin Street, Fifth Floor, Boston, MA  02110-1301  USA

#include <string>
#include <vector>
#include <sys/stat.h>
#include <hilog/log.h>

#include "main.h"

#define GDS3D_LOG_DOMAIN 0x003D
#define GDS3D_LOG_TAG "GDS3D"
#define GDS3D_LOGI(...) OH_LOG_Print(LOG_APP, LOG_INFO, GDS3D_LOG_DOMAIN, GDS3D_LOG_TAG, __VA_ARGS__)
#define GDS3D_LOGW(...) OH_LOG_Print(LOG_APP, LOG_WARN, GDS3D_LOG_DOMAIN, GDS3D_LOG_TAG, __VA_ARGS__)
#define GDS3D_LOGE(...) OH_LOG_Print(LOG_APP, LOG_ERROR, GDS3D_LOG_DOMAIN, GDS3D_LOG_TAG, __VA_ARGS__)

// Mouse movement scale factor: the drag movement reported to the engine is
// scaled by this factor to lower the mouse sensitivity
#define GDS3D_MOUSE_SENSITIVITY 0.5f

// The single window manager instance (wm is declared extern in gdsoglviewer/windowmanager.h)
static Wm_OHOS *g_root = NULL;

// HarmonyOS OH_NativeXComponent_KeyCode (see ace/xcomponent/native_xcomponent_key_event.h)
// Referenced by value because the SDK key enum names collide with the GDS3D EventKey enum.
#define OHOS_KEY_0 2000
#define OHOS_KEY_9 2009
#define OHOS_KEY_DPAD_UP 2012
#define OHOS_KEY_DPAD_DOWN 2013
#define OHOS_KEY_DPAD_LEFT 2014
#define OHOS_KEY_DPAD_RIGHT 2015
#define OHOS_KEY_A 2017
#define OHOS_KEY_Z 2042
#define OHOS_KEY_COMMA 2043
#define OHOS_KEY_PERIOD 2044
#define OHOS_KEY_ALT_LEFT 2045
#define OHOS_KEY_ALT_RIGHT 2046
#define OHOS_KEY_SHIFT_LEFT 2047
#define OHOS_KEY_SHIFT_RIGHT 2048
#define OHOS_KEY_TAB 2049
#define OHOS_KEY_SPACE 2050
#define OHOS_KEY_ENTER 2054
#define OHOS_KEY_DEL 2055
#define OHOS_KEY_GRAVE 2056
#define OHOS_KEY_MINUS 2057
#define OHOS_KEY_EQUALS 2058
#define OHOS_KEY_LEFT_BRACKET 2059
#define OHOS_KEY_RIGHT_BRACKET 2060
#define OHOS_KEY_BACKSLASH 2061
#define OHOS_KEY_SEMICOLON 2062
#define OHOS_KEY_APOSTROPHE 2063
#define OHOS_KEY_SLASH 2064
#define OHOS_KEY_PAGE_UP 2068
#define OHOS_KEY_PAGE_DOWN 2069
#define OHOS_KEY_ESCAPE 2070
#define OHOS_KEY_FORWARD_DEL 2071
#define OHOS_KEY_CTRL_LEFT 2072
#define OHOS_KEY_CTRL_RIGHT 2073
#define OHOS_KEY_CAPS_LOCK 2074
#define OHOS_KEY_SCROLL_LOCK 2075
#define OHOS_KEY_MOVE_HOME 2081
#define OHOS_KEY_MOVE_END 2082
#define OHOS_KEY_INSERT 2083
#define OHOS_KEY_F1 2090
#define OHOS_KEY_F12 2101
#define OHOS_KEY_NUM_LOCK 2102
#define OHOS_KEY_NUMPAD_0 2103
#define OHOS_KEY_NUMPAD_9 2112
#define OHOS_KEY_NUMPAD_DIVIDE 2113
#define OHOS_KEY_NUMPAD_MULTIPLY 2114
#define OHOS_KEY_NUMPAD_SUBTRACT 2115
#define OHOS_KEY_NUMPAD_ADD 2116
#define OHOS_KEY_NUMPAD_DOT 2117
#define OHOS_KEY_NUMPAD_COMMA 2118
#define OHOS_KEY_NUMPAD_ENTER 2119

// OH_NativeXComponent_KeyAction values
#define OHOS_KEY_ACTION_UNKNOWN -1
#define OHOS_KEY_ACTION_DOWN 0
#define OHOS_KEY_ACTION_UP 1

EventKey Wm_OHOS::translateKey(int key)
{
	// Alphanumerical and printable characters
	if(key >= OHOS_KEY_A && key <= OHOS_KEY_Z)
		return (EventKey)(KEY_A + (key - OHOS_KEY_A));
	if(key >= OHOS_KEY_0 && key <= OHOS_KEY_9)
		return (EventKey)(KEY_0 + (key - OHOS_KEY_0));

	switch(key)
	{
	case OHOS_KEY_MINUS:
		return KEY_MINUS;
	case OHOS_KEY_EQUALS:
		return KEY_PLUS;
	case OHOS_KEY_COMMA:
		return KEY_COMMA;
	case OHOS_KEY_PERIOD:
		return KEY_PERIOD;
	case OHOS_KEY_SEMICOLON:
		return KEY_COLON;
	case OHOS_KEY_SLASH:
		return KEY_SLASH;
	case OHOS_KEY_GRAVE:
		return KEY_TILDE;
	case OHOS_KEY_LEFT_BRACKET:
		return KEY_BRACKET_O;
	case OHOS_KEY_BACKSLASH:
		return KEY_BACKSLASH;
	case OHOS_KEY_RIGHT_BRACKET:
		return KEY_BRACKET_C;
	case OHOS_KEY_APOSTROPHE:
		return KEY_QUOTE;
	case OHOS_KEY_SHIFT_LEFT:
		return KEY_LSHIFT;
	case OHOS_KEY_SHIFT_RIGHT:
		return KEY_RSHIFT;
	case OHOS_KEY_CTRL_LEFT:
		return KEY_LCTRL;
	case OHOS_KEY_CTRL_RIGHT:
		return KEY_RCTRL;
	case OHOS_KEY_ALT_LEFT:
		return KEY_LALT;
	case OHOS_KEY_ALT_RIGHT:
		return KEY_RALT;
	case OHOS_KEY_DPAD_LEFT:
		return KEY_LEFT;
	case OHOS_KEY_DPAD_RIGHT:
		return KEY_RIGHT;
	case OHOS_KEY_DPAD_UP:
		return KEY_UP;
	case OHOS_KEY_DPAD_DOWN:
		return KEY_DOWN;
	}

	if(key >= OHOS_KEY_F1 && key <= OHOS_KEY_F12)
		return (EventKey)(KEY_F1 + (key - OHOS_KEY_F1));

	if(key >= OHOS_KEY_NUMPAD_0 && key <= OHOS_KEY_NUMPAD_9)
		return (EventKey)(KEY_N0 + (key - OHOS_KEY_NUMPAD_0));

	switch(key)
	{
	case OHOS_KEY_NUMPAD_ADD:
		return KEY_N_ADD;
	case OHOS_KEY_NUMPAD_SUBTRACT:
		return KEY_N_SUBTRACT;
	case OHOS_KEY_NUMPAD_MULTIPLY:
		return KEY_N_MULTIPLY;
	case OHOS_KEY_NUMPAD_DIVIDE:
		return KEY_N_DIVIDE;
	case OHOS_KEY_NUMPAD_DOT:
	case OHOS_KEY_NUMPAD_COMMA:
		return KEY_N_DECIMAL;
	case OHOS_KEY_NUMPAD_ENTER:
	case OHOS_KEY_ENTER:
		return KEY_ENTER;
	case OHOS_KEY_SPACE:
		return KEY_SPACE;
	case OHOS_KEY_TAB:
		return KEY_TAB;
	case OHOS_KEY_DEL:
		return KEY_BACKSPACE;
	case OHOS_KEY_ESCAPE:
		return KEY_ESC;
	case OHOS_KEY_FORWARD_DEL:
		return KEY_DEL;
	case OHOS_KEY_INSERT:
		return KEY_INS;
	case OHOS_KEY_MOVE_END:
		return KEY_END;
	case OHOS_KEY_MOVE_HOME:
		return KEY_HOME;
	case OHOS_KEY_PAGE_UP:
		return KEY_PGUP;
	case OHOS_KEY_PAGE_DOWN:
		return KEY_PGDOWN;
	case OHOS_KEY_CAPS_LOCK:
		return KEY_CAPSLOCK;
	case OHOS_KEY_NUM_LOCK:
		return KEY_NUMLOCK;
	case OHOS_KEY_SCROLL_LOCK:
		return KEY_SCROLLOCK;
	}

	return KEY_NONE; // This should never happen..
}

Wm_OHOS::Wm_OHOS()
{
	eglDisplay = EGL_NO_DISPLAY;
	eglSurface = EGL_NO_SURFACE;
	eglContext = EGL_NO_CONTEXT;
	eglConfig = NULL;
	nativeWindow = NULL;
	font = 0;
	active = false;
	run = false;

	twoFinger = false;
	pinchDistance = 0.0f;

	dragAnchorX = dragLastX = 0.0f;
	dragAnchorY = dragLastY = 0.0f;
	wasHiddenMouse = false;
}

Wm_OHOS::~Wm_OHOS()
{
	for(unsigned int i=0;i<timers.size();i++)
		delete timers[i];

	deinitEGL();
}

bool Wm_OHOS::initEGL()
{
	if(eglDisplay == EGL_NO_DISPLAY)
	{
		eglDisplay = eglGetDisplay(EGL_DEFAULT_DISPLAY);
		if(eglDisplay == EGL_NO_DISPLAY)
		{
			GDS3D_LOGE("eglGetDisplay failed");
			return false;
		}

		EGLint majorVersion;
		EGLint minorVersion;
		if(!eglInitialize(eglDisplay, &majorVersion, &minorVersion))
		{
			GDS3D_LOGE("eglInitialize failed");
			return false;
		}
	}

	EGLint numConfigs = 0;
	EGLint attribs[] = {
		EGL_SURFACE_TYPE, EGL_WINDOW_BIT,
		EGL_RENDERABLE_TYPE, EGL_OPENGL_ES3_BIT,
		EGL_RED_SIZE, 8,
		EGL_GREEN_SIZE, 8,
		EGL_BLUE_SIZE, 8,
		EGL_ALPHA_SIZE, 8,
		EGL_DEPTH_SIZE, 16,
		EGL_NONE
	};
	if(!eglChooseConfig(eglDisplay, attribs, &eglConfig, 1, &numConfigs) || numConfigs < 1)
	{
		GDS3D_LOGE("eglChooseConfig failed");
		return false;
	}

	if(eglContext == EGL_NO_CONTEXT)
	{
		static const EGLint ctxAttribs[] = { EGL_CONTEXT_CLIENT_VERSION, 3, EGL_NONE };
		eglContext = eglCreateContext(eglDisplay, eglConfig, EGL_NO_CONTEXT, ctxAttribs);
		if(eglContext == EGL_NO_CONTEXT)
		{
			GDS3D_LOGE("eglCreateContext failed (error 0x%{public}x)", eglGetError());
			return false;
		}
	}

	eglSurface = eglCreateWindowSurface(eglDisplay, eglConfig, (EGLNativeWindowType)nativeWindow, NULL);
	if(eglSurface == EGL_NO_SURFACE)
	{
		GDS3D_LOGE("eglCreateWindowSurface failed (error 0x%{public}x)", eglGetError());
		return false;
	}

	if(!eglMakeCurrent(eglDisplay, eglSurface, eglSurface, eglContext))
	{
		GDS3D_LOGE("eglMakeCurrent failed (error 0x%{public}x)", eglGetError());
		return false;
	}

	return true;
}

void Wm_OHOS::deinitEGL()
{
	if(eglDisplay != EGL_NO_DISPLAY)
	{
		eglMakeCurrent(eglDisplay, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
		if(eglSurface != EGL_NO_SURFACE)
		{
			eglDestroySurface(eglDisplay, eglSurface);
			eglSurface = EGL_NO_SURFACE;
		}
		if(eglContext != EGL_NO_CONTEXT)
		{
			eglDestroyContext(eglDisplay, eglContext);
			eglContext = EGL_NO_CONTEXT;
		}
		eglTerminate(eglDisplay);
		eglDisplay = EGL_NO_DISPLAY;
	}
}

void Wm_OHOS::gl_finish()
{
	// Swap buffers
	glFinish();
	eglSwapBuffers(eglDisplay, eglSurface);
}

bool Wm_OHOS::hide_mouse( void )
{
	// Base class behavior (no hardware cursor on a touch screen)
	return WindowManager::hide_mouse();
}

bool Wm_OHOS::show_mouse( void )
{
	// Base class behavior
	return WindowManager::show_mouse();
}

void Wm_OHOS::change_cursor( int shape )
{
	// No hardware cursor on a touch screen, nothing to do
}

void Wm_OHOS::move_mouse( int x, int y )
{
	// Touch pointers cannot be warped, nothing to do
}

GLuint Wm_OHOS::get_font()
{
	return font;
}

float Wm_OHOS::timer( struct htime *t, int reset )
{
	float delta;
	struct timespec offset;
	clock_gettime(CLOCK_MONOTONIC, &offset);

	htime_OHOS *t2 = (htime_OHOS*) t; // Static cast

	delta = (float) ( offset.tv_sec - t2->start.tv_sec ) +
		(float) ( offset.tv_nsec - t2->start.tv_nsec ) / 1e9;

	if( reset )
	{
		t2->start.tv_sec = offset.tv_sec;
		t2->start.tv_nsec = offset.tv_nsec;
	}

	return delta;
}

htime* Wm_OHOS::new_timer()
{
	htime_OHOS *t = new htime_OHOS;

	timers.push_back(t);

	return t;
}

void Wm_OHOS::render_text(int x, int y, const char * text, VECTOR4D color)
{
	// OpenGL ES has no display list based bitmap fonts (glRasterPos/glCallLists).
	// The gl1compat layer renders text with an embedded 8x8 bitmap font
	// texture atlas instead (gl1compat.cpp, font8x8_basic.h).
	GLfloat c[4] = { (GLfloat) color.x, (GLfloat) color.y, (GLfloat) color.z, (GLfloat) color.w };
	gl1c_renderText(x, y, text, c);
}

bool Wm_OHOS::query_update(FILE *f)
{
	struct stat attrib;

	if(!fstat(fileno(f), &attrib))
	{
		if(low_date_time[f] != attrib.st_mtime && attrib.st_size > 0) // Is the file updated?
		{
			low_date_time[f] = attrib.st_mtime;
			return true;
		}
	}

	return false;
}

int Wm_OHOS::main(const char *processFile, const char *gdsFile, const char *topcell, OHNativeWindow *window)
{
	nativeWindow = window;

	// Build the command line for the common command line parser:
	// GDS3D -p <process definition file> -i <GDSII file> [-t <topcell>]
	std::vector<std::string> args;
	args.push_back("GDS3D");
	args.push_back("-p");
	args.push_back(processFile);
	args.push_back("-i");
	args.push_back(gdsFile);
	if(topcell && topcell[0] != '\0')
	{
		args.push_back("-t");
		args.push_back(topcell);
	}

	std::vector<char *> argv;
	for(unsigned int i=0;i<args.size();i++)
		argv.push_back(const_cast<char *>(args[i].c_str()));

	// Parse commandlines
	if(!commandLineParameters((int)argv.size(), &argv[0]))
		return 1;

	// Create the EGL context on the XComponent surface
	if(!initEGL())
		return 1;

	// Query the surface size
	int32_t width = 1024, height = 768;
	OH_NativeWindow_NativeWindowHandleOpt(nativeWindow, GET_BUFFER_GEOMETRY, &height, &width);

	screenWidth = width;
	screenHeight = height;

	resize(screenWidth, screenHeight);
	init();

	run = true;
	active = true;

	GDS3D_LOGI("GDS3D started on surface %{public}dx%{public}d", screenWidth, screenHeight);

	return 0;
}

void Wm_OHOS::onSurfaceChanged(uint64_t width, uint64_t height)
{
	if(width != (uint64_t)screenWidth || height != (uint64_t)screenHeight)
	{
		screenWidth = (int)width;
		screenHeight = (int)height;
		resize(screenWidth, screenHeight);
		GDS3D_LOGI("Surface resized to %{public}dx%{public}d", screenWidth, screenHeight);
	}
}

void Wm_OHOS::onSurfaceDestroyed()
{
	active = false;

	if(eglDisplay != EGL_NO_DISPLAY)
	{
		eglMakeCurrent(eglDisplay, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
		if(eglSurface != EGL_NO_SURFACE)
		{
			eglDestroySurface(eglDisplay, eglSurface);
			eglSurface = EGL_NO_SURFACE;
		}
	}
}

void Wm_OHOS::requestFrame()
{
	if(!run || !active)
		return;

	if(eglDisplay != EGL_NO_DISPLAY && eglSurface != EGL_NO_SURFACE)
	{
		if(eglMakeCurrent(eglDisplay, eglSurface, eglSurface, eglContext))
		{
			draw();
			gl_finish();
		}
	}
}

void Wm_OHOS::onTouchEvent(const GDS3D_TouchEvent &touchEvent)
{
	if(!run)
		return;

	unsigned int pressedCount = 0;

	// Update the state of all known touch points and count the pressed fingers
	for(uint32_t i=0;i<touchEvent.numPoints && i<GDS3D_MAX_TOUCH_POINTS;i++)
	{
		const GDS3D_TouchPoint &p = touchEvent.points[i];

		if(p.isPressed)
			pressedCount++;

		touch_point &tp = touches[p.id];
		tp.pressed = p.isPressed;
		tp.x = p.x;
		tp.y = p.y;
	}

	if(touchEvent.type == GDS3D_TOUCH_DOWN)
	{
		if(pressedCount == 1)
		{
			// Start of a single finger gesture: tap or drag (rotate)
			tapStartX = touchEvent.x;
			tapStartY = touchEvent.y;
			clock_gettime(CLOCK_MONOTONIC, &tapStartTime);
			twoFinger = false;
		}
		else if(pressedCount == 2)
		{
			// Second finger landed: start of a two finger gesture (pan / pinch)
			twoFinger = true;
			float dx = 0.0f, dy = 0.0f;
			unsigned int found = 0;
			for(map<int,touch_point>::iterator it = touches.begin(); it != touches.end() && found < 2; ++it)
			{
				if(it->second.pressed)
				{
					if(found == 0)
					{
						dx = it->second.x;
						dy = it->second.y;
					}
					else
					{
						dx = it->second.x - dx;
						dy = it->second.y - dy;
					}
					found++;
				}
			}
			pinchDistance = sqrtf(dx*dx + dy*dy);
		}
	}
	else if(touchEvent.type == GDS3D_TOUCH_MOVE)
	{
		if(pressedCount == 1 && !twoFinger)
		{
			// Single finger drag: rotate the view (like dragging with the left mouse button)
			event( EVENT_MOUSE_MOVE, 0, (int)touchEvent.x, (int)touchEvent.y, false, false, false );
		}
		else if(pressedCount == 2 && twoFinger)
		{
			// Two finger pan: strafe / walk (like dragging with the right mouse button)
			float dx = 0.0f, dy = 0.0f, mx = 0.0f, my = 0.0f;
			unsigned int found = 0;
			for(map<int,touch_point>::iterator it = touches.begin(); it != touches.end() && found < 2; ++it)
			{
				if(it->second.pressed)
				{
					if(found == 0)
					{
						dx = it->second.x;
						dy = it->second.y;
					}
					else
					{
						dx = it->second.x - dx;
						dy = it->second.y - dy;
					}
					mx += it->second.x * 0.5f;
					my += it->second.y * 0.5f;
					found++;
				}
			}

			if(found == 2)
			{
				event( EVENT_MOUSE_MOVE, 1, (int)mx, (int)my, false, false, false );

				// Pinch: move up / down (like the scroll wheel)
				float distance = sqrtf(dx*dx + dy*dy);
				if(fabsf(distance - pinchDistance) > 10.0f)
				{
					if(distance > pinchDistance)
						event( EVENT_BUTTON_DOWN, 2, (int)mx, (int)my, false, false, false ); // Wheel up
					else
						event( EVENT_BUTTON_DOWN, 3, (int)mx, (int)my, false, false, false ); // Wheel down
					pinchDistance = distance;
				}
			}
		}
	}
	else if(touchEvent.type == GDS3D_TOUCH_UP || touchEvent.type == GDS3D_TOUCH_CANCEL)
	{
		if(pressedCount == 0)
		{
			if(!twoFinger && touchEvent.type == GDS3D_TOUCH_UP)
			{
				// Finger released: send a click when this was a tap (short and without much movement)
				struct timespec now;
				clock_gettime(CLOCK_MONOTONIC, &now);
				float duration = (float) ( now.tv_sec - tapStartTime.tv_sec ) +
					(float) ( now.tv_nsec - tapStartTime.tv_nsec ) / 1e9;
				float dx = touchEvent.x - tapStartX;
				float dy = touchEvent.y - tapStartY;

				if(duration < 0.3f && dx*dx + dy*dy < 400.0f)
				{
					event( EVENT_BUTTON_DOWN, 0, (int)touchEvent.x, (int)touchEvent.y, false, false, false );
					event( EVENT_BUTTON_UP, 0, (int)touchEvent.x, (int)touchEvent.y, false, false, false );
				}
			}

			twoFinger = false;
			touches.clear();
		}
		else if(pressedCount < 2)
		{
			// One of the two fingers was lifted, end the two finger gesture
			twoFinger = false;
		}
	}
}

// Anchor a new drag at the given position. The engine stores the same
// position as mouse_prev_x/y on the button down event.
void Wm_OHOS::dragStart(float x, float y)
{
	dragAnchorX = dragLastX = x;
	dragAnchorY = dragLastY = y;
}

// Feed an incremental position to the engine: the reported position stays
// close to the drag anchor (like on the desktop, where the cursor is warped
// back to the anchor) and the movement is scaled to lower the sensitivity.
void Wm_OHOS::dragMove(float x, float y, int button)
{
	float ex = dragAnchorX + (x - dragLastX) * GDS3D_MOUSE_SENSITIVITY;
	float ey = dragAnchorY + (y - dragLastY) * GDS3D_MOUSE_SENSITIVITY;
	dragLastX = x;
	dragLastY = y;
	event( EVENT_MOUSE_MOVE, button, (int)ex, (int)ey, false, false, false );
}

void Wm_OHOS::onMouseEvent(const GDS3D_MouseEvent &mouseEvent)
{
	if(!run)
		return;

	int button;
	switch(mouseEvent.button)
	{
	case GDS3D_BUTTON_LEFT:
		button = 0;
		break;
	case GDS3D_BUTTON_RIGHT:
		button = 1;
		break;
	default:
		button = -1;
		break;
	}

	switch(mouseEvent.action)
	{
	case GDS3D_MOUSE_PRESS:
		if(button >= 0)
			event( EVENT_BUTTON_DOWN, button, (int)mouseEvent.x, (int)mouseEvent.y, false, false, false );
		// In captured mouse mode (M key) the engine keeps its anchor at the
		// screen center: only re-anchor on a normal (visible cursor) press
		if(!hidden_mouse)
			dragStart(mouseEvent.x, mouseEvent.y);
		break;

	case GDS3D_MOUSE_RELEASE:
		if(button >= 0)
			event( EVENT_BUTTON_UP, button, (int)mouseEvent.x, (int)mouseEvent.y, false, false, false );
		if(!hidden_mouse)
			dragStart(mouseEvent.x, mouseEvent.y);
		break;

	case GDS3D_MOUSE_MOVE:
		if(button == 0 || button == 1)
		{
			// Drag with a pressed button: convert the absolute position to
			// an incremental one around the drag anchor (see dragMove)
			dragMove(mouseEvent.x, mouseEvent.y, button);
		}
		else if(hidden_mouse)
		{
			// Captured mouse (M key): the engine anchors at the screen
			// center, apply the same incremental conversion
			if(!wasHiddenMouse)
			{
				dragAnchorX = screenWidth / 2.0f;
				dragAnchorY = screenHeight / 2.0f;
				dragLastX = mouseEvent.x;
				dragLastY = mouseEvent.y;
			}
			dragMove(mouseEvent.x, mouseEvent.y, button);
		}
		else
		{
			event( EVENT_MOUSE_MOVE, button, (int)mouseEvent.x, (int)mouseEvent.y, false, false, false );
		}
		wasHiddenMouse = hidden_mouse;
		break;

	default:
		break;
	}
}

void Wm_OHOS::onWheelEvent(const GDS3D_WheelEvent &wheelEvent)
{
	if(!run)
		return;

	// Touchpad pinch: the engine moves the camera forward (zoom in, data 4)
	// or backward (zoom out, data 5)
	if(wheelEvent.zoom > 0)
	{
		event( EVENT_BUTTON_DOWN, 4, (int)wheelEvent.x, (int)wheelEvent.y, false, false, false );
		return;
	}
	if(wheelEvent.zoom < 0)
	{
		event( EVENT_BUTTON_DOWN, 5, (int)wheelEvent.x, (int)wheelEvent.y, false, false, false );
		return;
	}

	// The engine treats the wheel as buttons: 2 = wheel up, 3 = wheel down
	// (same as the X11 Button4/Button5 mapping in linux/main.cpp)
	int button = (wheelEvent.delta < 0.0f) ? 2 : 3;
	event( EVENT_BUTTON_DOWN, button, (int)wheelEvent.x, (int)wheelEvent.y,
		wheelEvent.shift != 0, wheelEvent.ctrl != 0, wheelEvent.alt != 0 );
}

void Wm_OHOS::onKeyEvent(int action, int keycode)
{
	if(!run)
		return;

	EventKey key = translateKey(keycode);
	if(key == KEY_NONE)
		return;

	if(action == OHOS_KEY_ACTION_DOWN)
		event( EVENT_KEY_DOWN, key, -1, -1, false, false, false );
	else if(action == OHOS_KEY_ACTION_UP)
		event( EVENT_KEY_UP, key, -1, -1, false, false, false );
}

// Full teardown so the viewer can be restarted with other files: release
// the engine objects while the EGL context is still alive (they own GL
// resources), then release EGL itself and reset the GL1 compatibility
// layer so it re-creates its objects on the next start
void Wm_OHOS::shutdown()
{
	run = false;
	active = false;

	if(eglDisplay != EGL_NO_DISPLAY && eglSurface != EGL_NO_SURFACE && eglContext != EGL_NO_CONTEXT)
		eglMakeCurrent(eglDisplay, eglSurface, eglSurface, eglContext);

	ReleaseEngine();

	deinitEGL();

	gl1c_reset();
}

// Bridge implementation (see gds3d_bridge.h), called by xcomponent_adapter.cpp

extern "C" int gds3d_main(const char *processFile, const char *gdsFile, const char *topcell, void *nativeWindow)
{
	if(g_root != NULL)
	{
		GDS3D_LOGW("GDS3D already started");
		return 0;
	}

	g_root = new Wm_OHOS();
	wm = g_root;

	// F8 screenshots are saved next to the loaded files: derive the
	// screenshot base from the GDS file directory (application sandbox,
	// always writable); the engine appends "<number>.bmp"
	std::string screenshotDir(gdsFile != NULL ? gdsFile : "");
	size_t lastSlash = screenshotDir.find_last_of('/');
	if(lastSlash != std::string::npos)
		set_screenshot_base((screenshotDir.substr(0, lastSlash) + "/screenshot").c_str());
	else
		set_screenshot_base("screenshot");

	if(g_root->main(processFile, gdsFile, topcell, (OHNativeWindow *)nativeWindow) != 0)
	{
		delete g_root;
		g_root = NULL;
		wm = NULL;
		return 1;
	}

	return 0;
}

extern "C" void gds3d_surface_changed(uint64_t width, uint64_t height)
{
	if(g_root != NULL)
		g_root->onSurfaceChanged(width, height);
}

extern "C" void gds3d_surface_destroyed(void)
{
	if(g_root != NULL)
		g_root->onSurfaceDestroyed();
}

extern "C" void gds3d_frame(void)
{
	if(g_root != NULL)
		g_root->requestFrame();
}

extern "C" void gds3d_touch(const struct GDS3D_TouchEvent *event)
{
	if(g_root != NULL && event != NULL)
		g_root->onTouchEvent(*event);
}

extern "C" void gds3d_mouse(const struct GDS3D_MouseEvent *event)
{
	if(g_root != NULL && event != NULL)
		g_root->onMouseEvent(*event);
}

extern "C" void gds3d_wheel(const struct GDS3D_WheelEvent *event)
{
	if(g_root != NULL && event != NULL)
		g_root->onWheelEvent(*event);
}

extern "C" void gds3d_key(int action, int keycode)
{
	if(g_root != NULL)
		g_root->onKeyEvent(action, keycode);
}

extern "C" void gds3d_center_view(void)
{
	if(g_root != NULL && g_root->getWorld() != NULL)
		g_root->getWorld()->center_view();
}

extern "C" void gds3d_set_screenshot_callback(void (*callback)(const char *path))
{
	set_screenshot_callback(callback);
}

extern "C" void gds3d_stop(void)
{
	if(g_root == NULL)
		return;

	// Full teardown: the viewer can be started again with other files
	// (gds3d_main creates a fresh Wm_OHOS)
	g_root->shutdown();

	delete g_root;
	g_root = NULL;
	wm = NULL;
}
