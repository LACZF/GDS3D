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

#ifndef __GDS3D_BRIDGE_H__
#define __GDS3D_BRIDGE_H__

// Neutral interface between the HarmonyOS SDK facing XComponent adapter
// (xcomponent_adapter.cpp) and the GDS3D engine (main.cpp).
//
// This header must not include any HarmonyOS SDK header: the SDK key event
// header defines a global C enum with generic names (KEY_A, KEY_HOME, ...)
// that collides with the GDS3D EventKey enum (gdsoglviewer/key_list.h).

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define GDS3D_MAX_TOUCH_POINTS 10

// Touch event types (same values as OH_NATIVEXCOMPONENT_DOWN/UP/MOVE/CANCEL)
#define GDS3D_TOUCH_DOWN 0
#define GDS3D_TOUCH_UP 1
#define GDS3D_TOUCH_MOVE 2
#define GDS3D_TOUCH_CANCEL 3

// Mouse event actions (adapter converts from OH_NATIVEXCOMPONENT_MOUSE_*)
#define GDS3D_MOUSE_NONE 0
#define GDS3D_MOUSE_PRESS 1
#define GDS3D_MOUSE_RELEASE 2
#define GDS3D_MOUSE_MOVE 3
#define GDS3D_MOUSE_CANCEL 4

// Mouse buttons (adapter converts from OH_NATIVEXCOMPONENT_*_BUTTON)
#define GDS3D_BUTTON_NONE -1
#define GDS3D_BUTTON_LEFT 0
#define GDS3D_BUTTON_RIGHT 1
#define GDS3D_BUTTON_MIDDLE 2

struct GDS3D_TouchPoint {
	int32_t id;
	float x;
	float y;
	bool isPressed;
};

struct GDS3D_TouchEvent {
	int32_t id;
	float x;
	float y;
	int type;
	uint32_t numPoints;
	struct GDS3D_TouchPoint points[GDS3D_MAX_TOUCH_POINTS];
};

struct GDS3D_MouseEvent {
	float x;
	float y;
	int action;
	int button;
};

// Wheel / scroll event (mouse wheel, touchpad scroll, touchpad pinch)
// delta: value of the vertical scroll axis; positive = scrolled backward
// (wheel down), negative = scrolled forward (wheel up)
// zoom: 0 = vertical scroll, 1 = pinch out (zoom in), -1 = pinch in
// (zoom out)
struct GDS3D_WheelEvent {
	float x;
	float y;
	float delta;
	int ctrl;
	int alt;
	int shift;
	int zoom;
};

// Called by the XComponent adapter (xcomponent_adapter.cpp)

// Parse the given process definition and GDSII file and initialize the scene.
// The native window is the OHNativeWindow of the XComponent surface.
// Returns 0 on success.
int gds3d_main(const char *processFile, const char *gdsFile, const char *topcell, void *nativeWindow);

void gds3d_surface_changed(uint64_t width, uint64_t height);
void gds3d_surface_destroyed(void);
void gds3d_frame(void);
void gds3d_touch(const struct GDS3D_TouchEvent *event);
void gds3d_mouse(const struct GDS3D_MouseEvent *event);
void gds3d_wheel(const struct GDS3D_WheelEvent *event);
void gds3d_key(int action, int keycode);
// Recenter the view on the layout center without changing the viewing
// angle or the zoom
void gds3d_center_view(void);
// Reset the whole display to the startup default: viewing angle,
// zoom and position (engine init_viewposition)
void gds3d_reset_view(void);
// Show / hide the in-app help window (the keymap overlay, same as the
// F1 key)
void gds3d_toggle_help(void);
// Set the callback invoked with the absolute path of every screenshot
// saved by the engine (F8) so the adapter can copy it into the system
// photo gallery
void gds3d_set_screenshot_callback(void (*callback)(const char *path));
// Set the callback invoked with the absolute path of every GMSH .geo
// file written by the F key export so the adapter can hand it to the
// user (document save picker)
void gds3d_set_export_callback(void (*callback)(const char *path));
// Set the callback invoked (from the export thread) with the F key
// export progress in percent (0-100) so the adapter can show a
// progress indication in the UI
void gds3d_set_export_progress_callback(void (*callback)(int percent));
// Stop the viewer. When a background geo export is running this only
// arms a waiter (which requests the export cancellation) and returns
// immediately (the UI thread must not block on the export): the waiter
// reports through the stop wait callback and the teardown itself
// (gds3d_stop_sync) then runs on the UI thread via
// gds3d_stop_wait_complete. Without a running export the teardown runs
// synchronously before returning
void gds3d_stop(void);
// The actual engine teardown (release the engine and EGL): runs on the
// UI thread, either synchronously from gds3d_stop when no export is
// running or from gds3d_stop_wait_complete after the waiter reported
// the cancelled export finished
void gds3d_stop_sync(void);
// Called on the UI thread by the adapter's stop wait handler (the
// waiter thread reported a cancelled export finished): completes the
// pending stop. Returns 1 when the engine teardown was completed (a
// deferred launch may run now), 0 when the stop is still pending (a
// new export started, the waiter was re-armed) or was already
// completed (stale report)
int gds3d_stop_wait_complete(void);
// Whether an async stop is in flight (a waiter thread is waiting for
// the cancelled geo export): launch() must defer the (re)start until
// the stop wait handler completed the teardown
int gds3d_is_stopping(void);
// Set the callback invoked (from the waiter thread) when a cancelled
// geo export has exited, so the adapter can marshal
// gds3d_stop_wait_complete and any pending relaunch back to the UI
// thread
void gds3d_set_stop_wait_callback(void (*callback)(void));

#ifdef __cplusplus
}
#endif

#endif
