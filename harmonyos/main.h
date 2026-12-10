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

#ifndef __MAIN_H__
#define __MAIN_H__

#include "../gdsoglviewer/windowmanager.h"
#include "gds3d_bridge.h"

#include <EGL/egl.h>
#include <GLES3/gl3.h>
#include <native_window/external_window.h>
#include <time.h>

class htime_OHOS : public htime
{
public:
	struct timespec start;
};

class Wm_OHOS : public WindowManager
{
private:
	EGLDisplay eglDisplay;
	EGLSurface eglSurface;
	EGLContext eglContext;
	EGLConfig eglConfig;
	OHNativeWindow *nativeWindow;
	GLuint font;
	bool run;
	bool active;
	vector<htime*> timers;
	map<FILE*,time_t> low_date_time, high_date_time;

	// Touch gesture state
	struct touch_point {
		float x, y;
		uint64_t updatedMs;	// Monotonic time of the last position refresh (a real pressed finger is refreshed by every event)
	};
	map<int, touch_point> touches;	// Currently pressed fingers by finger id (tracked from the event stream, isPressed is not reliable)
	float tapStartX, tapStartY;	// Single finger tap detection
	bool twoFinger;			// Multi touch gesture (pan/zoom/twist) seen, until the last finger goes up
	float twoFingerStartX, twoFingerStartY;	// Midpoint where the two finger gesture started
	bool zoomEngaged;		// Pinch zoom engaged (clear finger distance change seen)
	bool twistEngaged;		// Two finger twist rotation engaged
	float twistAccum;		// Twist angle accumulated before the rotation engages
	float twistLastAngle;		// Angle of the finger pair at the previous event
	bool rotateDrag;		// Single finger rotation drag engaged (button down 0 sent)
	bool panDrag;			// Two finger pan engaged (button down 6 sent)
	float pinchStartDistance;	// Finger distance when the two finger gesture started
	int pinchZoomLevel;		// Pinch zoom steps applied so far in this gesture
	bool mouseHeld;			// A mouse button is currently pressed (a touchpad tap synthesizes a mouse press/release pair)
	float lastMouseX, lastMouseY;	// Position of the last mouse event
	uint64_t mouseBtnMs;		// Monotonic time of the last mouse button press/release

	void startPan(float x, float y);

	EventKey translateKey(int keycode);

	// Mouse drag handling. The engine anchors a drag at the button down
	// position and expects every move event close to that anchor: on the
	// desktop the cursor is warped back to the anchor with move_mouse(),
	// which is impossible on HarmonyOS. dragMove() converts the absolute
	// positions to incremental ones around the anchor, scaled by
	// GDS3D_MOUSE_SENSITIVITY (main.cpp) to lower the sensitivity.
	float dragAnchorX, dragAnchorY;
	float dragLastX, dragLastY;
	bool wasHiddenMouse;

	void dragStart(float x, float y);
	void dragMove(float x, float y, int button);

	bool initEGL();
	void deinitEGL();

public:
	Wm_OHOS();
	~Wm_OHOS();

	void gl_finish();
	bool hide_mouse(void);
	bool show_mouse(void);
	void change_cursor(int shape);
	void move_mouse(int x, int y);
	GLuint get_font();
	float timer( htime *t, int reset );
	htime* new_timer();
	void render_text(int x, int y, const char * text, VECTOR4D color);
	void render_text(int x, int y, const char * text, VECTOR4D color, float scale);
	bool query_update(FILE *f);

	// HarmonyOS entry points, driven by the XComponent adapter through gds3d_bridge.h
	int main(const char *processFile, const char *gdsFile, const char *topcell, OHNativeWindow *window);	// Parse files, create EGL context and initialize the scene
	void onSurfaceChanged(uint64_t width, uint64_t height);			// Surface was resized
	void onSurfaceDestroyed();							// Release EGL resources
	void requestFrame();								// Draw one frame and swap buffers (called on vsync)
	void onTouchEvent(const GDS3D_TouchEvent &touchEvent);				// Touch screen gesture -> engine events
	void onMouseEvent(const GDS3D_MouseEvent &mouseEvent);				// Mouse (HarmonyOS PC / 2-in-1 devices)
	void onWheelEvent(const GDS3D_WheelEvent &wheelEvent);				// Mouse wheel / touchpad scroll
	void onKeyEvent(int action, int keycode);					// Keyboard -> engine events
	void shutdown();								// Full teardown: release the engine and EGL so the viewer can be restarted
};

#endif
