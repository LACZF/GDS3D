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
#include <thread>
#include <sys/stat.h>
#include <hilog/log.h>

#include "main.h"
#include "../gdsoglviewer/outputStream.h"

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

// The top cell the viewer was loaded with (recorded by gds3d_main after
// the parse completed). The reset button restores it: a top cell picked
// in the top map window is a transient inspection state, reset returns
// to the very first layout view
static std::string g_initialTopcell;

// Async stop state (see gds3d_stop): set while the background waiter
// thread waits for a cancelled geo export to unwind, before the actual
// teardown runs on the UI thread. Only touched on the UI thread.
static bool g_stop_pending = false;
// Invoked by the waiter thread (see gds3d_stop) once the export has
// exited: marshals the real teardown back to the UI thread
static void (*g_stop_wait_callback)(void) = NULL;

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
	twoFingerStartX = 0.0f;
	twoFingerStartY = 0.0f;
	pinchStartDistance = 0.0f;
	pinchZoomLevel = 0;
	zoomEngaged = false;
	twistEngaged = false;
	twistAccum = 0.0f;
	twistLastAngle = 0.0f;
	rotateDrag = false;
	panDrag = false;
	mouseHeld = false;
	lastMouseX = lastMouseY = 0.0f;
	mouseBtnMs = 0;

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
	render_text(x, y, text, color, 1.0f);
}

void Wm_OHOS::render_text(int x, int y, const char * text, VECTOR4D color, float scale)
{
	// OpenGL ES has no display list based bitmap fonts (glRasterPos/glCallLists).
	// The gl1compat layer renders text with an embedded 8x8 bitmap font
	// texture atlas instead (gl1compat.cpp, font8x8_basic.h), scaled by
	// "scale" so the overlay windows can enlarge their text.
	GLfloat c[4] = { (GLfloat) color.x, (GLfloat) color.y, (GLfloat) color.z, (GLfloat) color.w };
	gl1c_renderText(x, y, text, c, scale);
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

// Movement (in pixels) after which a touch becomes a drag instead of a tap
#define GDS3D_TOUCH_DRAG_THRESHOLD 12.0f

// Relative change of the finger distance (fraction of the distance at the
// gesture start) that engages the pinch zoom: below it the fingers are
// considered to slide (pan) and no zoom happens
#define GDS3D_TOUCH_PINCH_LOCK_RATIO 0.25f

// Relative change of the finger distance (fraction of the distance at the
// gesture start) that produces one zoom step
#define GDS3D_TOUCH_PINCH_ZOOM_RATIO 0.12f

// Twist angle (in radians, about 8 degrees) that engages the two finger
// twist rotation: below it the finger pair is considered to wobble
#define GDS3D_TOUCH_TWIST_ENGAGE_ANGLE 0.14f

// Single event finger pair angle change (in radians, about 20 degrees)
// above which the change is a pair order swap or a tracking glitch, not
// a rotation: the twist ignores it and drops the accumulated angle
#define GDS3D_TOUCH_TWIST_GLITCH_ANGLE 0.35f

// Finger distance deviation from the gesture start (fraction of the
// start distance) that resets the twist accumulation: a real twist
// keeps the finger distance, while a pinch also drifts the pair angle
// (one finger position lagging the other) and must never accumulate
// to the twist engage angle
#define GDS3D_TOUCH_TWIST_PINCH_GUARD 0.08f

// A tracked finger whose position was not refreshed for this long is
// considered lifted: real pressed fingers are refreshed by every touch
// event (their own events or the points array), while a finger whose
// lift event was never delivered (or was reported under another
// finger's id) goes stale and would otherwise stay tracked forever,
// turning later single finger drags into two finger gestures
#define GDS3D_TOUCH_STALE_MS 250

// Monotonic clock in milliseconds, used for the touch finger staleness
static uint64_t gds3d_monotonic_ms()
{
	struct timespec ts;
	clock_gettime(CLOCK_MONOTONIC, &ts);
	return (uint64_t)ts.tv_sec * 1000u + (uint64_t)ts.tv_nsec / 1000000u;
}

void Wm_OHOS::onTouchEvent(const GDS3D_TouchEvent &touchEvent)
{
	if(!run)
		return;

	uint64_t stampMs = gds3d_monotonic_ms();

	// Drop the stale fingers first: a finger whose position has not
	// been refreshed for a while is no longer pressed (its lift was
	// never delivered), and a fresh gesture must not see it
	for(map<int,touch_point>::iterator it = touches.begin(); it != touches.end(); )
	{
		if(stampMs - it->second.updatedMs > GDS3D_TOUCH_STALE_MS)
			touches.erase(it++);
		else
			++it;
	}

	// The isPressed flag of the touch points is not reliable on all
	// devices (it can stay false even while the finger is down): track
	// the pressed fingers from the event stream itself. A finger joins
	// the touches map on its DOWN event (or on its first MOVE, should
	// the DOWN be missed) and leaves on its UP / CANCEL event, so the
	// map holds exactly the currently pressed fingers.

	// Update the tracked fingers from the points array: the position of
	// every already tracked finger, and the tracking of a new finger
	// that first appears in a multi point event. Some devices report
	// the second finger landing not as its own down event but as a move
	// of the first finger that carries two points: without picking the
	// new finger up from the array there, it would never be tracked
	// and every two finger gesture would look like a single finger one.
	// A single point event adds nothing: on a device whose point ids
	// and event id would not match, that could double-track a finger.
	for(uint32_t i=0;i<touchEvent.numPoints && i<GDS3D_MAX_TOUCH_POINTS;i++)
	{
		const GDS3D_TouchPoint &p = touchEvent.points[i];

		map<int,touch_point>::iterator it = touches.find(p.id);
		if(it != touches.end())
		{
			it->second.x = p.x;
			it->second.y = p.y;
			it->second.updatedMs = stampMs;
		}
		else if(touchEvent.numPoints >= 2)
		{
			touch_point &tp = touches[p.id];
			tp.x = p.x;
			tp.y = p.y;
			tp.updatedMs = stampMs;
		}
	}

	if(touchEvent.type == GDS3D_TOUCH_DOWN)
	{
		// A finger landed: start tracking it
		touch_point &tp = touches[touchEvent.id];
		tp.x = touchEvent.x;
		tp.y = touchEvent.y;
		tp.updatedMs = stampMs;
	}
	else if(touchEvent.type == GDS3D_TOUCH_MOVE)
	{
		map<int,touch_point>::iterator it = touches.find(touchEvent.id);
		if(it != touches.end())
		{
			// Refresh the moving finger from the event itself too:
			// a device that reports no points array still moves it
			it->second.x = touchEvent.x;
			it->second.y = touchEvent.y;
			it->second.updatedMs = stampMs;
		}
		else
		{
			// This finger was never tracked (its DOWN was missed):
			// start tracking it now so a drag still works
			touch_point &tp = touches[touchEvent.id];
			tp.x = touchEvent.x;
			tp.y = touchEvent.y;
			tp.updatedMs = stampMs;

			if(touches.size() == 1)
			{
				// First finger: also set up the tap candidate the
				// missed DOWN would have initialized
				tapStartX = touchEvent.x;
				tapStartY = touchEvent.y;
				twoFinger = false;
				rotateDrag = false;
			}
		}
	}
	else if(touchEvent.type == GDS3D_TOUCH_UP)
	{
		// The finger went up: stop tracking it
		touches.erase(touchEvent.id);
	}
	else if(touchEvent.type == GDS3D_TOUCH_CANCEL)
	{
		// The system canceled the touch (palm, stolen gesture): forget
		// the whole gesture, not only the reported finger
		touches.clear();
	}

	// A touchpad tap on a HarmonyOS PC is delivered BOTH as a
	// synthesized touch sequence AND as a mouse press/release pair at
	// the same position. Feeding both into the engine would toggle a
	// list entry twice (no visible change), so while a mouse button is
	// held — or was released a moment ago — near the touch position,
	// the touch events are duplicates of the mouse events: the finger
	// tracking above is kept, but every gesture and click below is
	// skipped and the mouse path drives the interaction alone.
	if((mouseHeld || stampMs - mouseBtnMs < 150) &&
	   fabsf(touchEvent.x - lastMouseX) + fabsf(touchEvent.y - lastMouseY) < 80.0f)
		return;

	// Count the pressed fingers and locate the first two of them
	// (single finger position / two finger pair). The tracked fingers
	// are the primary source; a device that reports every finger with
	// the same id can never fill the map with two entries, so when the
	// map falls short of a pair, a multi point event with two distinct
	// positions provides the pair directly from the points array.
	unsigned int pressedCount = 0;
	float x1 = 0.0f, y1 = 0.0f, x2 = 0.0f, y2 = 0.0f;
	for(map<int,touch_point>::iterator it = touches.begin(); it != touches.end(); ++it)
	{
		if(pressedCount == 0)
		{
			x1 = it->second.x;
			y1 = it->second.y;
		}
		else if(pressedCount == 1)
		{
			x2 = it->second.x;
			y2 = it->second.y;
		}
		pressedCount++;
	}
	if(pressedCount < 2 && touchEvent.type != GDS3D_TOUCH_CANCEL && touchEvent.numPoints >= 2)
	{
		const GDS3D_TouchPoint &p1 = touchEvent.points[0];
		const GDS3D_TouchPoint &p2 = touchEvent.points[1];
		if(fabsf(p2.x - p1.x) + fabsf(p2.y - p1.y) > 1.0f)
		{
			x1 = p1.x;
			y1 = p1.y;
			x2 = p2.x;
			y2 = p2.y;
			pressedCount = 2;
		}
	}

	// Two finger gesture start: on whatever event first sees two
	// pressed fingers. The second finger landing is a down event on
	// most devices, but on some it is only a move of the first finger
	// carrying the new point, so the start cannot key on the event
	// type alone.
	if(!twoFinger && pressedCount >= 2)
	{
		// Second finger landed: two finger gesture (pan / pinch / twist).
		// The pan starts right away; the zoom and the twist engage only
		// on a clear pinch (finger distance change) or twist (angle
		// change), so a plain two finger slide only pans.
		if(rotateDrag)
		{
			// End the single finger rotation drag
			event( EVENT_BUTTON_UP, 0, (int)touchEvent.x, (int)touchEvent.y, false, false, false );
			rotateDrag = false;
		}
		twoFinger = true;
		pinchStartDistance = sqrtf((x2-x1)*(x2-x1) + (y2-y1)*(y2-y1));
		pinchZoomLevel = 0;
		zoomEngaged = false;
		twistEngaged = false;
		twistAccum = 0.0f;
		twistLastAngle = atan2f(y2-y1, x2-x1);
		twoFingerStartX = (x1+x2)*0.5f;
		twoFingerStartY = (y1+y2)*0.5f;
		startPan((x1+x2)*0.5f, (y1+y2)*0.5f);
		GDS3D_LOGI("Touch: two finger gesture started");
	}
	else if(twoFinger && pressedCount == 1)
	{
		// One of the two fingers went up: end the pan. The gesture
		// stays a multi touch one until the last finger goes up, the
		// remaining finger does nothing on its own.
		if(panDrag)
		{
			event( EVENT_BUTTON_UP, 6, (int)touchEvent.x, (int)touchEvent.y, false, false, false );
			panDrag = false;
		}
	}

	if(touchEvent.type == GDS3D_TOUCH_DOWN)
	{
		if(pressedCount == 1)
		{
			// First finger landed: a tap or a single finger drag (rotate)
			tapStartX = touchEvent.x;
			tapStartY = touchEvent.y;
			twoFinger = false;
			rotateDrag = false;
		}
	}
	else if(touchEvent.type == GDS3D_TOUCH_MOVE)
	{
		if(twoFinger && pressedCount >= 2)
		{
			float mx = (x1+x2)*0.5f;
			float my = (y1+y2)*0.5f;
			float distance = sqrtf((x2-x1)*(x2-x1) + (y2-y1)*(y2-y1));
			float angle = atan2f(y2-y1, x2-x1);

			// Two finger pan: the scene follows the midpoint of the
			// fingers (engine data 6, a grab pan in the screen plane)
			dragMove(mx, my, 6);

			float midDx = mx - twoFingerStartX;
			float midDy = my - twoFingerStartY;
			float midMove = sqrtf(midDx*midDx + midDy*midDy);
			float distChange = fabsf(distance - pinchStartDistance);

			// Two finger pinch zoom (engine data 4 / 5): engages only when
			// the finger distance clearly changes more than the midpoint
			// moves (a deliberate pinch, not a two finger slide with the
			// fingers drifting apart a little), then zooms one step per
			// crossed distance band. The pinch and the twist both read
			// the same finger pair geometry: whichever engages first owns
			// the gesture, a twist already engaged locks the zoom out
			// (and the other way around below).
			if(pinchStartDistance > 1.0f)
			{
				int level;
				if(distance >= pinchStartDistance)
					level = (int)( (distance - pinchStartDistance) / (pinchStartDistance * GDS3D_TOUCH_PINCH_ZOOM_RATIO) );
				else
					level = - (int)( (pinchStartDistance - distance) / (pinchStartDistance * GDS3D_TOUCH_PINCH_ZOOM_RATIO) );

				if(!zoomEngaged && !twistEngaged && distChange > pinchStartDistance * GDS3D_TOUCH_PINCH_LOCK_RATIO && distChange > 1.5f * midMove)
				{
					zoomEngaged = true;
					GDS3D_LOGI("Touch: pinch zoom engaged");
					// Do not replay the bands below the engage level at
					// once: start one band behind so the zoom eases in
					pinchZoomLevel = (level > 0) ? level - 1 : level + 1;
				}

				if(zoomEngaged)
				{
					while(level > pinchZoomLevel)
					{
						event( EVENT_BUTTON_DOWN, 4, (int)mx, (int)my, false, false, false ); // Pinch out: zoom in
						pinchZoomLevel++;
					}
					while(level < pinchZoomLevel)
					{
						event( EVENT_BUTTON_DOWN, 5, (int)mx, (int)my, false, false, false ); // Pinch in: zoom out
						pinchZoomLevel--;
					}
				}
			}

			// Two finger twist: rotates the layout in the screen plane
			// (engine data 7, a direct _ry update). Engages after a clear
			// one way rotation of the finger pair: the angle wobble of a
			// plain pan never accumulates to the engage angle (a direction
			// change drops what was accumulated), and a pair order swap
			// (the two tracked points trading places, seen as a near 180
			// degrees single event jump) is not a rotation at all. A
			// pinch zoom that already engaged locks the twist out: the
			// fingers curving during a pinch must not rotate the view.
			if(!zoomEngaged)
			{
				float twistDelta = angle - twistLastAngle;
				if(twistDelta > (float)M_PI)
					twistDelta -= 2.0f * (float)M_PI;
				else if(twistDelta < -(float)M_PI)
					twistDelta += 2.0f * (float)M_PI;
				twistLastAngle = angle;

				if(fabsf(twistDelta) <= GDS3D_TOUCH_TWIST_GLITCH_ANGLE)
				{
					if(!twistEngaged)
					{
						// The fingers pinching apart drops the accumulated
						// angle: a real twist keeps the finger distance, while
						// a pinch also drifts the pair angle (one finger
						// position lagging the other) and must never
						// accumulate to the engage angle
						if(distChange > GDS3D_TOUCH_TWIST_PINCH_GUARD * pinchStartDistance)
							twistAccum = 0.0f;
						// Only a consistent one way rotation accumulates
						if((twistDelta < 0.0f && twistAccum > 0.0f) || (twistDelta > 0.0f && twistAccum < 0.0f))
							twistAccum = 0.0f;
						twistAccum += twistDelta;
						if(fabsf(twistAccum) >= GDS3D_TOUCH_TWIST_ENGAGE_ANGLE)
						{
							twistEngaged = true;
							GDS3D_LOGI("Touch: twist rotation engaged");
						}
					}
					if(twistEngaged)
					{
						// A positive delta twists the finger pair clockwise on the
						// screen (y grows downwards), which decreases the engine
						// _ry rotation
						float deg = twistDelta * (180.0f / (float)M_PI);
						event( EVENT_BUTTON_DOWN, 7, (int)(deg * 100.0f), (int)my, false, false, false );
					}
				}
				else
				{
					// A single event cannot turn the finger pair by a fifth of
					// a turn: the pair order swapped or the tracking glitched,
					// forget the accumulated angle and do not rotate
					twistAccum = 0.0f;
				}
			}
			else
			{
				// The pinch zoom owns the gesture: drop the twist state
				twistAccum = 0.0f;
			}
		}
		else if(!twoFinger && pressedCount == 1)
		{
			// Single finger drag: rotate the view (like dragging with
			// the left mouse button). The drag only engages after a
			// small movement so a short touch stays a tap (click).
			if(!rotateDrag)
			{
				float dx = x1 - tapStartX;
				float dy = y1 - tapStartY;
				if(dx*dx + dy*dy < GDS3D_TOUCH_DRAG_THRESHOLD * GDS3D_TOUCH_DRAG_THRESHOLD)
					return;
				event( EVENT_BUTTON_DOWN, 0, (int)x1, (int)y1, false, false, false );
				dragStart(x1, y1);
				rotateDrag = true;
				GDS3D_LOGI("Touch: rotation drag engaged");
			}
			dragMove(x1, y1, 0);
		}
	}
	else if(touchEvent.type == GDS3D_TOUCH_UP || touchEvent.type == GDS3D_TOUCH_CANCEL)
	{
		if(pressedCount == 0)
		{
			// Last finger went up: end the running gesture
			if(rotateDrag)
			{
				event( EVENT_BUTTON_UP, 0, (int)touchEvent.x, (int)touchEvent.y, false, false, false );
				rotateDrag = false;
			}
			else if(panDrag)
			{
				event( EVENT_BUTTON_UP, 6, (int)touchEvent.x, (int)touchEvent.y, false, false, false );
			}
			else if(!twoFinger && touchEvent.type == GDS3D_TOUCH_UP)
			{
				// Finger released: send a click when this was a tap (a press
				// without much movement — a deliberate press and hold that
				// stays in place is also a tap, the duration must not turn it
				// into a dead gesture)
				float dx = touchEvent.x - tapStartX;
				float dy = touchEvent.y - tapStartY;

				if(dx*dx + dy*dy < 400.0f)
				{
					event( EVENT_BUTTON_DOWN, 0, (int)touchEvent.x, (int)touchEvent.y, false, false, false );
					event( EVENT_BUTTON_UP, 0, (int)touchEvent.x, (int)touchEvent.y, false, false, false );
					GDS3D_LOGI("Touch: tap click at %{public}d, %{public}d", (int)touchEvent.x, (int)touchEvent.y);
				}
			}

		panDrag = false;
		twoFinger = false;
		zoomEngaged = false;
		twistEngaged = false;
		touches.clear();
	}
}
}

// Engage the two finger pan at the given midpoint: the engine needs the
// same button down event a drag starts with (it enables _mouse_control3 and
// stores the anchor), then dragMove() feeds it the incremental midpoint
// positions. Uses the touchscreen pan path (engine data 6): a grab pan in
// the screen plane, unlike the right mouse button drag which moves the
// camera forward/backward with a vertical movement.
void Wm_OHOS::startPan(float x, float y)
{
	event( EVENT_BUTTON_DOWN, 6, (int)x, (int)y, false, false, false );
	dragStart(x, y);
	panDrag = true;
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
	// A fresh drag starts with the engine's _first_move flag set: it only
	// accepts a move that lands more than ~10 pixels away from the anchor
	// of the button down event and uses that first move to drop the flag
	// (GDSParse_ogl::gl_event). The incremental positions below never get
	// that far on a slow drag, so the drag would never start: open the
	// gate once with a synthetic move. It only drops the flag (and hides
	// the cursor), it does not move the camera.
	GDSParse_ogl *world = getWorld();
	if(world != NULL && world->_first_move)
	{
		event( EVENT_MOUSE_MOVE, button, (int)(dragAnchorX + 12.0f), (int)(dragAnchorY + 12.0f), false, false, false );
	}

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
		mouseHeld = true;
		lastMouseX = mouseEvent.x;
		lastMouseY = mouseEvent.y;
		mouseBtnMs = gds3d_monotonic_ms();
		if(button >= 0)
			event( EVENT_BUTTON_DOWN, button, (int)mouseEvent.x, (int)mouseEvent.y, false, false, false );
		// In captured mouse mode (M key) the engine keeps its anchor at the
		// screen center: only re-anchor on a normal (visible cursor) press
		if(!hidden_mouse)
			dragStart(mouseEvent.x, mouseEvent.y);
		break;

	case GDS3D_MOUSE_RELEASE:
		mouseHeld = false;
		lastMouseX = mouseEvent.x;
		lastMouseY = mouseEvent.y;
		mouseBtnMs = gds3d_monotonic_ms();
		if(button >= 0)
			event( EVENT_BUTTON_UP, button, (int)mouseEvent.x, (int)mouseEvent.y, false, false, false );
		if(!hidden_mouse)
			dragStart(mouseEvent.x, mouseEvent.y);
		break;

	case GDS3D_MOUSE_MOVE:
		lastMouseX = mouseEvent.x;
		lastMouseY = mouseEvent.y;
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

	// Register this persistent ArkUI main thread as an OpenMP root so the
	// statically linked OpenMP runtime stays initialized for the whole
	// process lifetime. Without it the runtime tears itself down when the
	// last transient OpenMP thread exits (the F key GEO export thread):
	// __kmp_cleanup frees the unnamed critical lock while the weak
	// identity global .gomp_critical_user_.var keeps pointing at it, so
	// the next export dereferences freed memory (SIGSEGV with a NULL
	// lock pointer inside __kmp_acquire_ticket_lock). The volatile store
	// inside the region keeps the optimizer from deleting it as an empty
	// parallel region.
	static volatile int ompRootRegistered = 0;
	if(ompRootRegistered == 0)
	{
		ompRootRegistered = 1;
#pragma omp parallel
		{
			ompRootRegistered = 1;
		}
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

	// The F key GMSH .geo exports go to a "Gmsh_OutPut" directory next
	// to the loaded files (application sandbox, always writable; the
	// default relative "Gmsh_OutPut" would fall into the read-only
	// bundle directory)
	if(lastSlash != std::string::npos)
		set_geo_export_dir((screenshotDir.substr(0, lastSlash) + "/Gmsh_OutPut").c_str());

	g_initialTopcell.clear();

	if(g_root->main(processFile, gdsFile, topcell, (OHNativeWindow *)nativeWindow) != 0)
	{
		delete g_root;
		g_root = NULL;
		wm = NULL;
		return 1;
	}

	// Remember the top cell the viewer came up with: the reset button
	// restores it when the user switched to another top cell in the
	// top map window
	if(g_root->getWorld() != NULL && g_root->getWorld()->_topcell != NULL)
		g_initialTopcell = g_root->getWorld()->_topcell->GetName();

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

extern "C" void gds3d_reset_view(void)
{
	if(g_root != NULL && g_root->getWorld() != NULL) {
		GDSParse_ogl *world = g_root->getWorld();

		// Restore the top cell the viewer was loaded with: a top cell
		// picked in the top map window is a transient inspection
		// state, reset returns to the very first layout view
		if(world->_topcell != NULL && !g_initialTopcell.empty()
			&& strcmp(world->_topcell->GetName(), g_initialTopcell.c_str()) != 0) {
			world->SetTopcell(g_initialTopcell.c_str());
			world->initWorld();
		}

		world->init_viewposition();
		// Reset the layers together with the view: restore the
		// visibility of every layer to the state the process file was
		// loaded with and drop the highlighted net list (same as the
		// other places that change the layer visibility)
		if(g_root->getProcess() != NULL)
			g_root->getProcess()->ResetVisibility();
		if(world->_Objects != NULL)
			world->_Objects->ClearNetList();
	}
}

extern "C" void gds3d_toggle_help(void)
{
	// The in-app help (keymap overlay) is toggled by the F1 key up
	// event: route through the regular key path
	gds3d_key(OHOS_KEY_ACTION_UP, OHOS_KEY_F1);
}

extern "C" void gds3d_set_screenshot_callback(void (*callback)(const char *path))
{
	set_screenshot_callback(callback);
}

extern "C" void gds3d_set_export_callback(void (*callback)(const char *path))
{
	set_geo_export_callback(callback);
}

extern "C" void gds3d_set_export_progress_callback(void (*callback)(int percent))
{
	set_geo_progress_callback(callback);
}

// Waiter thread of an async stop (see gds3d_stop): waits for the
// cancelled geo export to unwind, then reports to the UI thread
// through the stop wait callback so the teardown runs there
static void spawn_stop_waiter(void)
{
	std::thread([]{
		wait_geo_export_done();
		if(g_stop_wait_callback != NULL)
			g_stop_wait_callback();
	}).detach();
}

extern "C" void gds3d_stop(void)
{
	if(g_root == NULL)
		return;

	// A running background geo export reads the object tree the
	// teardown frees: it must be finished before the engine may be
	// deleted. Waiting here would block the UI thread for the whole
	// export (THREAD_BLOCK_6S appfreeze when the user restarts the
	// viewer from a menu while an export runs), so when an export is
	// active the stop only arms a waiter (which requests the
	// cancellation) and returns immediately: the waiter reports
	// through the stop wait callback and the real teardown
	// (gds3d_stop_sync) then runs on the UI thread
	// (gds3d_stop_wait_complete)
	if(is_geo_export_running())
	{
		if(!g_stop_pending)
		{
			g_stop_pending = true;
			GDS3D_LOGI("Geo export running: stop deferred to background waiter");
			spawn_stop_waiter();
		}
		// Else: a waiter is already armed for this pending stop
		return;
	}

	// No export running. While a stop is pending the queued stop wait
	// handler completes the teardown shortly (the pending flag also
	// keeps a stop from tearing the engine down twice)
	if(!g_stop_pending)
		gds3d_stop_sync();
}

extern "C" int gds3d_stop_wait_complete(void)
{
	// Stale report: the stop was already completed
	if(!g_stop_pending)
		return 0;

	// A new export started while the stop was pending (the waiter only
	// waited for the previous one): cancel it and wait again
	if(is_geo_export_running())
	{
		GDS3D_LOGI("New geo export during pending stop: waiting again");
		spawn_stop_waiter();
		return 0;
	}

	gds3d_stop_sync();
	return 1;
}

extern "C" void gds3d_stop_sync(void)
{
	if(g_root == NULL)
	{
		g_stop_pending = false;
		return;
	}

	// Full teardown: the viewer can be started again with other files
	// (gds3d_main creates a fresh Wm_OHOS)
	g_root->shutdown();

	delete g_root;
	g_root = NULL;
	wm = NULL;

	g_stop_pending = false;
}

extern "C" int gds3d_is_stopping(void)
{
	return g_stop_pending ? 1 : 0;
}

extern "C" void gds3d_set_stop_wait_callback(void (*callback)(void))
{
	g_stop_wait_callback = callback;
}
