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

// This unit is the only place that touches the HarmonyOS SDK XComponent API.
// It converts the SDK events to the neutral types of gds3d_bridge.h and
// forwards them to the GDS3D engine (main.cpp). It must not include any
// GDS3D engine header: the engine key enum (gdsoglviewer/key_list.h) collides
// with the SDK key code enum (ace/xcomponent/native_xcomponent_key_event.h).

#include <string>
#include <stdio.h>
#include <string.h>
#include <time.h>
#include <hilog/log.h>
#include <arkui/ui_input_event.h>

#include "xcomponent_adapter.h"
#include "gds3d_bridge.h"

#define GDS3D_LOG_DOMAIN 0x003D
#define GDS3D_LOG_TAG "GDS3D"
#define GDS3D_LOGI(...) OH_LOG_Print(LOG_APP, LOG_INFO, GDS3D_LOG_DOMAIN, GDS3D_LOG_TAG, __VA_ARGS__)
#define GDS3D_LOGW(...) OH_LOG_Print(LOG_APP, LOG_WARN, GDS3D_LOG_DOMAIN, GDS3D_LOG_TAG, __VA_ARGS__)
#define GDS3D_LOGE(...) OH_LOG_Print(LOG_APP, LOG_ERROR, GDS3D_LOG_DOMAIN, GDS3D_LOG_TAG, __VA_ARGS__)

// Arguments passed from ArkTS via gds3d.start()
static std::string g_processFile;
static std::string g_gdsFile;
static std::string g_topcell;

// ArkTS callback (gds3d.onScreenshot) invoked with the sandbox path of
// every screenshot saved by the engine so the UI can copy it into the
// system photo gallery
static napi_threadsafe_function g_screenshotTsfn = NULL;
// ArkTS callback (gds3d.onExport) invoked with the sandbox path of
// every GMSH .geo file written by the F key export so the UI can save
// it through the document save picker
static napi_threadsafe_function g_exportTsfn = NULL;
// ArkTS callback (gds3d.onExportProgress) invoked with the F key
// export progress in percent so the UI can show a progress indication
static napi_threadsafe_function g_exportProgressTsfn = NULL;
// Surface state
static bool g_started = false;
static bool g_hasSurface = false;
static OHNativeWindow *g_window = NULL;

// A (re)start was requested while an async stop was still waiting for
// the cancelled geo export: launch() deferred it, the stop wait
// handler runs it after gds3d_stop_sync
static bool g_restartPending = false;
// Marshals the end of an async stop from the waiter thread to the UI
// thread (the engine teardown and any pending relaunch must run there,
// serialized with the surface and frame callbacks)
static napi_threadsafe_function g_stopWaitTsfn = NULL;

static void launch()
{
	if(g_window == NULL)
		return;

	// The previous engine is still being torn down (an async stop is
	// waiting for the cancelled geo export): defer the launch, the stop
	// wait handler runs it once gds3d_stop_sync finished
	if(gds3d_is_stopping())
	{
		GDS3D_LOGI("Launch deferred: async stop still in progress");
		g_restartPending = true;
		return;
	}

	if(g_started)
		return;

	if(gds3d_main(g_processFile.c_str(), g_gdsFile.c_str(), g_topcell.c_str(), g_window) == 0)
	{
		g_started = true;
		GDS3D_LOGI("GDS3D launched with process file %{public}s", g_processFile.c_str());
	}
	else
	{
		GDS3D_LOGE("GDS3D failed to start");
	}
}

// Surface lifecycle and touch callbacks (OH_NativeXComponent_Callback)
static void OnSurfaceCreatedCB(OH_NativeXComponent *component, void *window)
{
	GDS3D_LOGI("XComponent surface created");
	g_window = (OHNativeWindow *)window;
	g_hasSurface = true;

	if(!g_processFile.empty() && !g_gdsFile.empty())
		launch();
}

static void OnSurfaceChangedCB(OH_NativeXComponent *component, void *window)
{
	uint64_t width = 0;
	uint64_t height = 0;
	if(OH_NativeXComponent_GetXComponentSize(component, window, &width, &height) == OH_NATIVEXCOMPONENT_RESULT_SUCCESS)
	{
		gds3d_surface_changed(width, height);
	}
}

static void OnSurfaceDestroyedCB(OH_NativeXComponent *component, void *window)
{
	GDS3D_LOGI("XComponent surface destroyed");
	g_hasSurface = false;
	g_window = NULL;

	gds3d_surface_destroyed();
}

static void DispatchTouchEventCB(OH_NativeXComponent *component, void *window)
{
	OH_NativeXComponent_TouchEvent sdkEvent;
	if(OH_NativeXComponent_GetTouchEvent(component, window, &sdkEvent) != OH_NATIVEXCOMPONENT_RESULT_SUCCESS)
		return;

	// Log every non move event and every 20th move one (a moving finger
	// floods the log otherwise), with the first two touch points so
	// device specific multi touch quirks stay diagnosable
	static uint32_t moveLogSample = 0;
	if(sdkEvent.type != OH_NATIVEXCOMPONENT_MOVE || (moveLogSample++ % 20) == 0)
	{
		char pointInfo[96] = "";
		if(sdkEvent.numPoints > 0)
		{
			snprintf(pointInfo, sizeof(pointInfo), " p0=%d:%.0f,%.0f",
				(int)sdkEvent.touchPoints[0].id, sdkEvent.touchPoints[0].x, sdkEvent.touchPoints[0].y);
		}
		if(sdkEvent.numPoints > 1)
		{
			char p1[40];
			snprintf(p1, sizeof(p1), " p1=%d:%.0f,%.0f",
				(int)sdkEvent.touchPoints[1].id, sdkEvent.touchPoints[1].x, sdkEvent.touchPoints[1].y);
			strncat(pointInfo, p1, sizeof(pointInfo) - strlen(pointInfo) - 1);
		}
		GDS3D_LOGI("Touch event: type=%{public}d id=%{public}d x=%{public}f y=%{public}f numPoints=%{public}u%{public}s",
			(int)sdkEvent.type, sdkEvent.id, sdkEvent.x, sdkEvent.y, sdkEvent.numPoints, pointInfo);
	}

	// Convert the SDK touch event to the neutral bridge type
	GDS3D_TouchEvent event;

	event.id = sdkEvent.id;
	event.x = sdkEvent.x;
	event.y = sdkEvent.y;
	switch(sdkEvent.type)
	{
	case OH_NATIVEXCOMPONENT_DOWN:
		event.type = GDS3D_TOUCH_DOWN;
		break;
	case OH_NATIVEXCOMPONENT_UP:
		event.type = GDS3D_TOUCH_UP;
		break;
	case OH_NATIVEXCOMPONENT_MOVE:
		event.type = GDS3D_TOUCH_MOVE;
		break;
	case OH_NATIVEXCOMPONENT_CANCEL:
		event.type = GDS3D_TOUCH_CANCEL;
		break;
	default:
		event.type = -1;
		break;
	}

	event.numPoints = sdkEvent.numPoints;
	if(event.numPoints > GDS3D_MAX_TOUCH_POINTS)
		event.numPoints = GDS3D_MAX_TOUCH_POINTS;
	for(uint32_t i=0;i<event.numPoints;i++)
	{
		event.points[i].id = sdkEvent.touchPoints[i].id;
		event.points[i].x = sdkEvent.touchPoints[i].x;
		event.points[i].y = sdkEvent.touchPoints[i].y;
		event.points[i].isPressed = sdkEvent.touchPoints[i].isPressed;
	}

	gds3d_touch(&event);
}

// Mouse callbacks for devices with a mouse (HarmonyOS PC / 2-in-1)
static float g_mouseX = 0.0f;
static float g_mouseY = 0.0f;

static void DispatchMouseEventCB(OH_NativeXComponent *component, void *window)
{
	OH_NativeXComponent_MouseEvent sdkEvent;
	if(OH_NativeXComponent_GetMouseEvent(component, window, &sdkEvent) != OH_NATIVEXCOMPONENT_RESULT_SUCCESS)
		return;

	// Log every non move event (a moving mouse floods the log otherwise)
	if(sdkEvent.action != OH_NATIVEXCOMPONENT_MOUSE_MOVE)
	{
		GDS3D_LOGI("Mouse event: action=%{public}d button=%{public}d x=%{public}f y=%{public}f",
			(int)sdkEvent.action, (int)sdkEvent.button, sdkEvent.x, sdkEvent.y);
	}

	// Track the mouse position for the wheel events (axis events do not
	// report a position)
	g_mouseX = sdkEvent.x;
	g_mouseY = sdkEvent.y;

	// Convert the SDK mouse event to the neutral bridge type
	GDS3D_MouseEvent event;

	event.x = sdkEvent.x;
	event.y = sdkEvent.y;
	switch(sdkEvent.action)
	{
	case OH_NATIVEXCOMPONENT_MOUSE_PRESS:
		event.action = GDS3D_MOUSE_PRESS;
		break;
	case OH_NATIVEXCOMPONENT_MOUSE_RELEASE:
		event.action = GDS3D_MOUSE_RELEASE;
		break;
	case OH_NATIVEXCOMPONENT_MOUSE_MOVE:
		event.action = GDS3D_MOUSE_MOVE;
		break;
	case OH_NATIVEXCOMPONENT_MOUSE_CANCEL:
		event.action = GDS3D_MOUSE_CANCEL;
		break;
	default:
		event.action = GDS3D_MOUSE_NONE;
		break;
	}

	switch(sdkEvent.button)
	{
	case OH_NATIVEXCOMPONENT_LEFT_BUTTON:
		event.button = GDS3D_BUTTON_LEFT;
		break;
	case OH_NATIVEXCOMPONENT_RIGHT_BUTTON:
		event.button = GDS3D_BUTTON_RIGHT;
		break;
	case OH_NATIVEXCOMPONENT_MIDDLE_BUTTON:
		event.button = GDS3D_BUTTON_MIDDLE;
		break;
	default:
		event.button = GDS3D_BUTTON_NONE;
		break;
	}

	gds3d_mouse(&event);
}

static void DispatchHoverEventCB(OH_NativeXComponent *component, bool isHover)
{
	// Hover is not used
}

// Axis events: mouse wheel and touchpad scroll. The mouse event callback
// does not deliver wheel input, so this uses the UIInputEvent callback
// (OH_NativeXComponent_RegisterUIInputEventCallback, axis events only).
//
// A mouse wheel reports one callback per notch (value in degrees): emit one
// wheel event per callback. A touchpad two finger swipe reports many small
// increments (value in px): accumulate them and emit one small wheel event
// per GDS3D_TOUCHPAD_STEP pixels of swipe, so the camera follows the fingers
// (swipe a little, move a little). Each touchpad wheel event is sent in the
// slow mode of the engine (the same as desktop shift+wheel, a 10x smaller
// step), otherwise the fixed impulse per wheel event would add up and the
// camera would fly off during a long swipe.
#define GDS3D_TOUCHPAD_STEP 15.0

// Ctrl / Alt + touchpad swipe toggles one layer visibility per wheel event:
// keep a coarse step so layers are not toggled rapid fire
#define GDS3D_TOUCHPAD_LAYER_STEP 80.0

// Touchpad pinch (two finger spread / pinch): the camera zooms in / out,
// one step per GDS3D_TOUCHPAD_PINCH_STEP of accumulated pinch scale change
#define GDS3D_TOUCHPAD_PINCH_STEP 0.04

// A gap larger than this between two pinch reports ends the pinch gesture
// (the scale restarts at 1.0 with the next gesture)
#define GDS3D_TOUCHPAD_PINCH_GAP 0.15

static double g_wheelAccum = 0.0;

static double g_pinchLastScale = 1.0;
static double g_pinchAccum = 0.0;
static struct timespec g_pinchLastTime = { 0, 0 };

static void sendWheelEvent(double delta, ArkUI_UIInputEvent *event, bool slow)
{
	GDS3D_WheelEvent wheelEvent;
	wheelEvent.x = g_mouseX;
	wheelEvent.y = g_mouseY;
	wheelEvent.delta = (float)delta;
	wheelEvent.ctrl = 0;
	wheelEvent.alt = 0;
	wheelEvent.shift = 0;
	wheelEvent.zoom = 0;

	uint64_t keys = 0;
	if(OH_ArkUI_UIInputEvent_GetModifierKeyStates(event, &keys) == 0)
	{
		wheelEvent.ctrl = (keys & ARKUI_MODIFIER_KEY_CTRL) ? 1 : 0;
		wheelEvent.alt = (keys & ARKUI_MODIFIER_KEY_ALT) ? 1 : 0;
		wheelEvent.shift = (keys & ARKUI_MODIFIER_KEY_SHIFT) ? 1 : 0;
	}

	// Slow mode: a 10x smaller movement step (engine shift+wheel), unless a
	// modifier actually redirects the wheel (layer visibility with Ctrl/Alt
	// or the real shift slow mode is held)
	if(slow && !wheelEvent.ctrl && !wheelEvent.alt && !wheelEvent.shift)
		wheelEvent.shift = 1;

	gds3d_wheel(&wheelEvent);
}

static void sendZoomEvent(int zoom)
{
	GDS3D_WheelEvent wheelEvent;
	wheelEvent.x = g_mouseX;
	wheelEvent.y = g_mouseY;
	wheelEvent.delta = 0.0f;
	wheelEvent.ctrl = 0;
	wheelEvent.alt = 0;
	wheelEvent.shift = 0;
	wheelEvent.zoom = zoom;

	gds3d_wheel(&wheelEvent);
}

static void UIInputEventCB(OH_NativeXComponent *component, ArkUI_UIInputEvent *event, ArkUI_UIInputEvent_Type type)
{
	if(type != ARKUI_UIINPUTEVENT_TYPE_AXIS)
		return;

	// Vertical scroll axis: positive = backward scrolling (wheel down),
	// negative = forward scrolling (wheel up)
	double delta = OH_ArkUI_AxisEvent_GetVerticalAxisValue(event);

	// Pinch axis: scale relative to the start of the pinch gesture (1.0),
	// 0.0 when the event carries no pinch data
	double pinch = OH_ArkUI_AxisEvent_GetPinchAxisScaleValue(event);

	if(delta == 0.0 && pinch <= 0.0)
		return;

	int32_t source = OH_ArkUI_UIInputEvent_GetSourceType(event);

	if(source == UI_INPUT_EVENT_SOURCE_TYPE_MOUSE)
	{
		// Mouse wheel: one callback per notch, emit directly
		if(delta != 0.0)
			sendWheelEvent(delta, event, false);
		return;
	}

	// Touchpad source: Ctrl/Alt held redirects the scroll to the layer
	// mode and must also mask any pinch value the system synthesizes
	// from ctrl + wheel
	uint64_t keys = 0;
	bool modifierHeld = false;
	if(OH_ArkUI_UIInputEvent_GetModifierKeyStates(event, &keys) == 0)
		modifierHeld = (keys & (ARKUI_MODIFIER_KEY_CTRL | ARKUI_MODIFIER_KEY_ALT)) != 0;

	// Touchpad two finger swipe: accumulate the px increments and emit one
	// small wheel event per step
	if(delta != 0.0)
	{
		double step = modifierHeld ? GDS3D_TOUCHPAD_LAYER_STEP : GDS3D_TOUCHPAD_STEP;

		g_wheelAccum += delta;
		if(g_wheelAccum >= step)
		{
			sendWheelEvent(step, event, true);
			g_wheelAccum = 0.0;
		}
		else if(g_wheelAccum <= -step)
		{
			sendWheelEvent(-step, event, true);
			g_wheelAccum = 0.0;
		}
	}

	// Touchpad pinch: zoom in on pinch out, zoom out on pinch in.
	// Skipped while Ctrl/Alt is held: the scroll then toggles layers and
	// the system may synthesize pinch values from ctrl + wheel
	if(pinch > 0.0 && !modifierHeld)
	{
		struct timespec now;
		clock_gettime(CLOCK_MONOTONIC, &now);
		double gap = (double)(now.tv_sec - g_pinchLastTime.tv_sec) +
			(double)(now.tv_nsec - g_pinchLastTime.tv_nsec) / 1e9;

		if(gap > GDS3D_TOUCHPAD_PINCH_GAP)
		{
			// New pinch gesture: the scale restarts at 1.0
			g_pinchLastScale = pinch;
			g_pinchAccum = 0.0;
		}
		g_pinchLastTime = now;

		g_pinchAccum += pinch - g_pinchLastScale;
		g_pinchLastScale = pinch;

		if(g_pinchAccum >= GDS3D_TOUCHPAD_PINCH_STEP)
		{
			sendZoomEvent(1); // Pinch out: zoom in
			g_pinchAccum = 0.0;
		}
		else if(g_pinchAccum <= -GDS3D_TOUCHPAD_PINCH_STEP)
		{
			sendZoomEvent(-1); // Pinch in: zoom out
			g_pinchAccum = 0.0;
		}
	}
}

// Key callback
static void KeyEventCB(OH_NativeXComponent *component, void *window)
{
	OH_NativeXComponent_KeyEvent *keyEvent = NULL;
	if(OH_NativeXComponent_GetKeyEvent(component, &keyEvent) != OH_NATIVEXCOMPONENT_RESULT_SUCCESS || keyEvent == NULL)
		return;

	OH_NativeXComponent_KeyAction action = OH_NATIVEXCOMPONENT_KEY_ACTION_UNKNOWN;
	OH_NativeXComponent_KeyCode code = KEY_UNKNOWN;
	OH_NativeXComponent_GetKeyEventAction(keyEvent, &action);
	OH_NativeXComponent_GetKeyEventCode(keyEvent, &code);

	GDS3D_LOGI("Key event: action=%{public}d code=%{public}d", (int) action, (int) code);

	gds3d_key((int)action, (int)code);
}

// Frame callback, runs on every vsync: draw and swap buffers
static void OnFrameCB(OH_NativeXComponent *component, uint64_t timestamp, uint64_t targetTimestamp)
{
	gds3d_frame();
}

// Runs on the UI thread when the waiter thread of an async stop
// reported the cancelled geo export finished: complete the stop there
// (serialized with the surface and frame callbacks), then run the
// launch deferred while the stop was in flight. A new export started
// during the pending stop re-arms the waiter
// (gds3d_stop_wait_complete returns 0) and the launch stays deferred
static void StopWaitTsfnCall(napi_env env, napi_value jsCallback, void *context, void *data)
{
	if(!gds3d_stop_wait_complete())
		return;

	if(g_restartPending)
	{
		g_restartPending = false;
		launch();
	}
}

// Engine callback (waiter thread, see gds3d_stop): the cancelled geo
// export exited, marshal the teardown to the UI thread
static void StopWaitCallback(void)
{
	GDS3D_LOGI("Cancelled geo export finished, completing the stop");
	if(g_stopWaitTsfn != NULL)
		napi_call_threadsafe_function(g_stopWaitTsfn, NULL, napi_tsfn_nonblocking);
}

// Empty JS function backing g_stopWaitTsfn: the real work happens in
// StopWaitTsfnCall, the threadsafe function is only used as a marshal
// to the UI thread
static napi_value StopWaitNoop(napi_env env, napi_callback_info info)
{
	napi_value undefined = NULL;
	napi_get_undefined(env, &undefined);
	return undefined;
}

// napi: gds3d.start(processFile, gdsFile [, topcell])
static napi_value Start(napi_env env, napi_callback_info info)
{
	size_t argc = 3;
	napi_value argv[3] = {NULL, NULL, NULL};
	napi_get_cb_info(env, info, &argc, argv, NULL, NULL);

	if(argc < 2)
	{
		napi_throw_error(env, NULL, "start(processFile: string, gdsFile: string, topcell?: string)");
		return NULL;
	}

	char buffer[1024];
	size_t length = 0;

	napi_get_value_string_utf8(env, argv[0], buffer, sizeof(buffer), &length);
	g_processFile = buffer;

	napi_get_value_string_utf8(env, argv[1], buffer, sizeof(buffer), &length);
	g_gdsFile = buffer;

	g_topcell.clear();
	if(argc >= 3)
	{
		napi_valuetype type;
		napi_typeof(env, argv[2], &type);
		if(type == napi_string)
		{
			napi_get_value_string_utf8(env, argv[2], buffer, sizeof(buffer), &length);
			g_topcell = buffer;
		}
	}

	if(g_hasSurface)
		launch();

	napi_value result = NULL;
	napi_get_boolean(env, g_started, &result);
	return result;
}

// napi: gds3d.stop()
static napi_value Stop(napi_env env, napi_callback_info info)
{
	// Full teardown of the viewer: the next start() (re)launches it,
	// so clear the launched flag that guards launch(). With a geo
	// export running this returns immediately (async stop): the flag
	// is cleared anyway so the deferred launch of a following start()
	// is not refused by launch()
	gds3d_stop();
	g_started = false;

	napi_value result = NULL;
	napi_get_undefined(env, &result);
	return result;
}

// napi: gds3d.pinch(scaleDelta)
// Touchpad pinch from the ArkUI gesture layer: this device does not
// deliver touchpad pinch through the raw axis callback, only through
// ArkUI PinchGesture, which calls this with the scale increment
static napi_value Pinch(napi_env env, napi_callback_info info)
{
	size_t argc = 1;
	napi_value argv[1] = {NULL};
	napi_get_cb_info(env, info, &argc, argv, NULL, NULL);

	if(argc < 1)
	{
		napi_throw_error(env, NULL, "pinch(scaleDelta: number)");
		return NULL;
	}

	double delta = 0.0;
	napi_get_value_double(env, argv[0], &delta);

	g_pinchAccum += delta;
	if(g_pinchAccum >= GDS3D_TOUCHPAD_PINCH_STEP)
	{
		sendZoomEvent(1); // Pinch out: zoom in
		g_pinchAccum = 0.0;
	}
	else if(g_pinchAccum <= -GDS3D_TOUCHPAD_PINCH_STEP)
	{
		sendZoomEvent(-1); // Pinch in: zoom out
		g_pinchAccum = 0.0;
	}

	napi_value result = NULL;
	napi_get_undefined(env, &result);
	return result;
}

// napi: gds3d.layerStep(direction)
// Per layer display stepping for the UI buttons: synthesizes the
// ctrl + wheel event the engine already handles (data 2 shows the
// first hidden layer, data 3 hides the last shown one)
static napi_value LayerStep(napi_env env, napi_callback_info info)
{
	size_t argc = 1;
	napi_value argv[1] = {NULL};
	napi_get_cb_info(env, info, &argc, argv, NULL, NULL);

	if(argc < 1)
	{
		napi_throw_error(env, NULL, "layerStep(direction: number)");
		return NULL;
	}

	int32_t direction = 0;
	napi_get_value_int32(env, argv[0], &direction);

	GDS3D_WheelEvent wheelEvent;
	wheelEvent.x = g_mouseX;
	wheelEvent.y = g_mouseY;
	// main.cpp maps a negative wheel delta to the engine data 2 (show
	// the first hidden layer) and a positive one to data 3 (hide the
	// last shown layer)
	wheelEvent.delta = (direction > 0) ? -1.0f : 1.0f;
	wheelEvent.ctrl = 1;
	wheelEvent.alt = 0;
	wheelEvent.shift = 0;
	wheelEvent.zoom = 0;
	gds3d_wheel(&wheelEvent);

	napi_value result = NULL;
	napi_get_undefined(env, &result);
	return result;
}

// napi: gds3d.centerView()
// Locate button: recenter the view on the layout center without
// changing the viewing angle or the zoom (engine center_view)
static napi_value CenterView(napi_env env, napi_callback_info info)
{
	gds3d_center_view();

	napi_value result = NULL;
	napi_get_undefined(env, &result);
	return result;
}

// napi: gds3d.resetView()
// Reset display button: restore the startup default view (angle,
// zoom and position, engine init_viewposition)
static napi_value ResetView(napi_env env, napi_callback_info info)
{
	gds3d_reset_view();

	napi_value result = NULL;
	napi_get_undefined(env, &result);
	return result;
}

// napi: gds3d.help()
// Help menu entry: show / hide the in-app help window (the keymap
// overlay, same as the F1 key)
static napi_value Help(napi_env env, napi_callback_info info)
{
	gds3d_toggle_help();

	napi_value result = NULL;
	napi_get_undefined(env, &result);
	return result;
}

// napi: gds3d.key(action, keycode)
// Menu entries: synthesize a keyboard event for the viewer, same path
// as the XComponent key callback (0 = key down, 1 = key up; the key
// codes are the HarmonyOS key codes, see the d.ts documentation)
static napi_value Key(napi_env env, napi_callback_info info)
{
	size_t argc = 2;
	napi_value argv[2] = {NULL, NULL};
	napi_get_cb_info(env, info, &argc, argv, NULL, NULL);

	if(argc < 2)
	{
		napi_throw_error(env, NULL, "key(action: number, keycode: number)");
		return NULL;
	}

	int32_t action = 0;
	int32_t keycode = 0;
	napi_get_value_int32(env, argv[0], &action);
	napi_get_value_int32(env, argv[1], &keycode);

	gds3d_key(action, keycode);

	napi_value result = NULL;
	napi_get_undefined(env, &result);
	return result;
}

// Runs on the ArkTS thread for every screenshot saved by the engine:
// calls the JS listener registered with gds3d.onScreenshot(path)
static void ScreenshotTsfnCall(napi_env env, napi_value jsCallback, void *context, void *data)
{
	// data is a strdup'ed path owned by this call
	napi_value path = NULL;
	napi_value undefined = NULL;
	if(napi_create_string_utf8(env, (const char *)data, NAPI_AUTO_LENGTH, &path) != napi_ok)
	{
		free(data);
		return;
	}
	napi_get_undefined(env, &undefined);
	napi_call_function(env, undefined, jsCallback, 1, &path, NULL);
	free(data);
}

// Engine callback: a screenshot was saved, forward its path to ArkTS
static void ScreenshotSavedCallback(const char *path)
{
	if(g_screenshotTsfn == NULL || path == NULL)
		return;

	char *data = strdup(path);
	if(data == NULL)
		return;
	if(napi_call_threadsafe_function(g_screenshotTsfn, data, napi_tsfn_nonblocking) != napi_ok)
		free(data);
}

// napi: gds3d.onScreenshot(callback)
// Register the ArkTS listener called with the path of every screenshot
// saved by the engine (F8)
static napi_value OnScreenshot(napi_env env, napi_callback_info info)
{
	size_t argc = 1;
	napi_value argv[1] = {NULL};
	napi_get_cb_info(env, info, &argc, argv, NULL, NULL);

	if(argc < 1)
	{
		napi_throw_error(env, NULL, "onScreenshot(callback: (path: string) => void)");
		return NULL;
	}

	napi_value resourceName = NULL;
	napi_create_string_utf8(env, "gds3dScreenshot", NAPI_AUTO_LENGTH, &resourceName);

	napi_threadsafe_function tsfn = NULL;
	if(napi_create_threadsafe_function(env, argv[0], NULL, resourceName,
		0, 1, NULL, NULL, NULL, ScreenshotTsfnCall, &tsfn) != napi_ok)
	{
		napi_throw_error(env, NULL, "onScreenshot: could not create the callback");
		return NULL;
	}

	if(g_screenshotTsfn != NULL)
		napi_release_threadsafe_function(g_screenshotTsfn, napi_tsfn_release);
	g_screenshotTsfn = tsfn;

	// Tell the engine to report every saved screenshot
	gds3d_set_screenshot_callback(ScreenshotSavedCallback);

	napi_value result = NULL;
	napi_get_undefined(env, &result);
	return result;
}

// Runs on the ArkTS thread for every .geo file exported by the engine:
// calls the JS listener registered with gds3d.onExport(path)
static void ExportTsfnCall(napi_env env, napi_value jsCallback, void *context, void *data)
{
	// data is a strdup'ed path owned by this call
	napi_value path = NULL;
	napi_value undefined = NULL;
	if(napi_create_string_utf8(env, (const char *)data, NAPI_AUTO_LENGTH, &path) != napi_ok)
	{
		free(data);
		return;
	}
	napi_get_undefined(env, &undefined);
	napi_call_function(env, undefined, jsCallback, 1, &path, NULL);
	free(data);
}

// Engine callback: a .geo file was exported, forward its path to ArkTS
static void GeoExportedCallback(const char *path)
{
	if(g_exportTsfn == NULL || path == NULL)
		return;

	char *data = strdup(path);
	if(data == NULL)
		return;
	if(napi_call_threadsafe_function(g_exportTsfn, data, napi_tsfn_nonblocking) != napi_ok)
		free(data);
}

// napi: gds3d.onExport(callback)
// Register the ArkTS listener called with the path of every GMSH .geo
// file exported by the engine (F key)
static napi_value OnExport(napi_env env, napi_callback_info info)
{
	size_t argc = 1;
	napi_value argv[1] = {NULL};
	napi_get_cb_info(env, info, &argc, argv, NULL, NULL);

	if(argc < 1)
	{
		napi_throw_error(env, NULL, "onExport(callback: (path: string) => void)");
		return NULL;
	}

	napi_value resourceName = NULL;
	napi_create_string_utf8(env, "gds3dExport", NAPI_AUTO_LENGTH, &resourceName);

	napi_threadsafe_function tsfn = NULL;
	if(napi_create_threadsafe_function(env, argv[0], NULL, resourceName,
		0, 1, NULL, NULL, NULL, ExportTsfnCall, &tsfn) != napi_ok)
	{
		napi_throw_error(env, NULL, "onExport: could not create the callback");
		return NULL;
	}

	if(g_exportTsfn != NULL)
		napi_release_threadsafe_function(g_exportTsfn, napi_tsfn_release);
	g_exportTsfn = tsfn;

	// Tell the engine to report every exported .geo file
	gds3d_set_export_callback(GeoExportedCallback);

	napi_value result = NULL;
	napi_get_undefined(env, &result);
	return result;
}

// Runs on the ArkTS thread for every F key export progress update:
// calls the JS listener registered with gds3d.onExportProgress(percent)
static void ExportProgressTsfnCall(napi_env env, napi_value jsCallback, void *context, void *data)
{
	// data is a malloc'ed int owned by this call
	int percent = *(int *)data;
	free(data);

	napi_value value = NULL;
	napi_value undefined = NULL;
	if(napi_create_int32(env, percent, &value) != napi_ok)
		return;
	napi_get_undefined(env, &undefined);
	napi_call_function(env, undefined, jsCallback, 1, &value, NULL);
}

// Engine callback: the export progress changed, forward it to ArkTS
static void ExportProgressCallback(int percent)
{
	GDS3D_LOGI("Export progress: %{public}d%%", percent);
	if(g_exportProgressTsfn == NULL)
		return;

	int *data = (int *)malloc(sizeof(int));
	if(data == NULL)
		return;
	*data = percent;
	if(napi_call_threadsafe_function(g_exportProgressTsfn, data, napi_tsfn_nonblocking) != napi_ok)
		free(data);
}

// napi: gds3d.onExportProgress(callback)
// Register the ArkTS listener called with the F key export progress in
// percent (0-100) so the UI can show a progress indication
static napi_value OnExportProgress(napi_env env, napi_callback_info info)
{
	size_t argc = 1;
	napi_value argv[1] = {NULL};
	napi_get_cb_info(env, info, &argc, argv, NULL, NULL);

	if(argc < 1)
	{
		napi_throw_error(env, NULL, "onExportProgress(callback: (percent: number) => void)");
		return NULL;
	}

	napi_value resourceName = NULL;
	napi_create_string_utf8(env, "gds3dExportProgress", NAPI_AUTO_LENGTH, &resourceName);

	napi_threadsafe_function tsfn = NULL;
	if(napi_create_threadsafe_function(env, argv[0], NULL, resourceName,
		0, 1, NULL, NULL, NULL, ExportProgressTsfnCall, &tsfn) != napi_ok)
	{
		napi_throw_error(env, NULL, "onExportProgress: could not create the callback");
		return NULL;
	}

	if(g_exportProgressTsfn != NULL)
		napi_release_threadsafe_function(g_exportProgressTsfn, napi_tsfn_release);
	g_exportProgressTsfn = tsfn;

	// Tell the engine to report the export progress
	gds3d_set_export_progress_callback(ExportProgressCallback);

	napi_value result = NULL;
	napi_get_undefined(env, &result);
	return result;
}

napi_value GDS3DAdapterInit(napi_env env, napi_value exports)
{
	// Marshal for the async stop (see gds3d_stop): the waiter thread
	// reports the end of a cancelled geo export, the engine teardown
	// and the deferred relaunch run on the UI thread
	// (StopWaitTsfnCall). Created first so it exists even when the
	// XComponent cannot be resolved below
	napi_value stopWaitResourceName = NULL;
	napi_create_string_utf8(env, "gds3dStopWait", NAPI_AUTO_LENGTH, &stopWaitResourceName);
	napi_value stopWaitNoop = NULL;
	napi_create_function(env, "gds3dStopWaitNoop", NAPI_AUTO_LENGTH, StopWaitNoop, NULL, &stopWaitNoop);
	if(g_stopWaitTsfn == NULL)
		napi_create_threadsafe_function(env, stopWaitNoop, NULL, stopWaitResourceName,
			0, 1, NULL, NULL, NULL, StopWaitTsfnCall, &g_stopWaitTsfn);
	gds3d_set_stop_wait_callback(StopWaitCallback);

	// Get the OH_NativeXComponent instance that ArkUI passes in the exports
	// when the XComponent is created with libraryname('gds3d')
	napi_value exportInstance = NULL;
	if(napi_get_named_property(env, exports, OH_NATIVE_XCOMPONENT_OBJ, &exportInstance) != napi_ok)
		return exports;

	OH_NativeXComponent *nativeXComponent = NULL;
	if(napi_unwrap(env, exportInstance, reinterpret_cast<void **>(&nativeXComponent)) != napi_ok)
		return exports;

	char id[OH_XCOMPONENT_ID_LEN_MAX + 1] = {};
	uint64_t idSize = OH_XCOMPONENT_ID_LEN_MAX + 1;
	if(OH_NativeXComponent_GetXComponentId(nativeXComponent, id, &idSize) != OH_NATIVEXCOMPONENT_RESULT_SUCCESS)
	{
		GDS3D_LOGE("GetXComponentId failed");
		return exports;
	}
	GDS3D_LOGI("Registering GDS3D on XComponent %{public}s", id);

	// Surface lifecycle and touch events
	static OH_NativeXComponent_Callback callback;
	callback.OnSurfaceCreated = OnSurfaceCreatedCB;
	callback.OnSurfaceChanged = OnSurfaceChangedCB;
	callback.OnSurfaceDestroyed = OnSurfaceDestroyedCB;
	callback.DispatchTouchEvent = DispatchTouchEventCB;
	OH_NativeXComponent_RegisterCallback(nativeXComponent, &callback);

	// Mouse events (devices with a mouse)
	static OH_NativeXComponent_MouseEvent_Callback mouseCallback;
	mouseCallback.DispatchMouseEvent = DispatchMouseEventCB;
	mouseCallback.DispatchHoverEvent = DispatchHoverEventCB;
	OH_NativeXComponent_RegisterMouseEventCallback(nativeXComponent, &mouseCallback);

	// Axis events: mouse wheel / touchpad scroll
	OH_NativeXComponent_RegisterUIInputEventCallback(nativeXComponent, UIInputEventCB, ARKUI_UIINPUTEVENT_TYPE_AXIS);

	// Keyboard events
	OH_NativeXComponent_RegisterKeyEventCallback(nativeXComponent, KeyEventCB);

	// Draw on every vsync
	OH_NativeXComponent_RegisterOnFrameCallback(nativeXComponent, OnFrameCB);

	return exports;
}

static napi_value ModuleInit(napi_env env, napi_value exports)
{
	// Export start/stop so ArkTS can drive the viewer
	napi_value fnStart = NULL;
	napi_create_function(env, "start", NAPI_AUTO_LENGTH, Start, NULL, &fnStart);
	napi_set_named_property(env, exports, "start", fnStart);

	napi_value fnStop = NULL;
	napi_create_function(env, "stop", NAPI_AUTO_LENGTH, Stop, NULL, &fnStop);
	napi_set_named_property(env, exports, "stop", fnStop);

	napi_value fnPinch = NULL;
	napi_create_function(env, "pinch", NAPI_AUTO_LENGTH, Pinch, NULL, &fnPinch);
	napi_set_named_property(env, exports, "pinch", fnPinch);

	napi_value fnLayerStep = NULL;
	napi_create_function(env, "layerStep", NAPI_AUTO_LENGTH, LayerStep, NULL, &fnLayerStep);
	napi_set_named_property(env, exports, "layerStep", fnLayerStep);

	napi_value fnCenterView = NULL;
	napi_create_function(env, "centerView", NAPI_AUTO_LENGTH, CenterView, NULL, &fnCenterView);
	napi_set_named_property(env, exports, "centerView", fnCenterView);

	napi_value fnResetView = NULL;
	napi_create_function(env, "resetView", NAPI_AUTO_LENGTH, ResetView, NULL, &fnResetView);
	napi_set_named_property(env, exports, "resetView", fnResetView);

	napi_value fnHelp = NULL;
	napi_create_function(env, "help", NAPI_AUTO_LENGTH, Help, NULL, &fnHelp);
	napi_set_named_property(env, exports, "help", fnHelp);

	napi_value fnKey = NULL;
	napi_create_function(env, "key", NAPI_AUTO_LENGTH, Key, NULL, &fnKey);
	napi_set_named_property(env, exports, "key", fnKey);

	napi_value fnOnScreenshot = NULL;
	napi_create_function(env, "onScreenshot", NAPI_AUTO_LENGTH, OnScreenshot, NULL, &fnOnScreenshot);
	napi_set_named_property(env, exports, "onScreenshot", fnOnScreenshot);

	napi_value fnOnExport = NULL;
	napi_create_function(env, "onExport", NAPI_AUTO_LENGTH, OnExport, NULL, &fnOnExport);
	napi_set_named_property(env, exports, "onExport", fnOnExport);

	napi_value fnOnExportProgress = NULL;
	napi_create_function(env, "onExportProgress", NAPI_AUTO_LENGTH, OnExportProgress, NULL, &fnOnExportProgress);
	napi_set_named_property(env, exports, "onExportProgress", fnOnExportProgress);

	// Wire up the XComponent callbacks when the module is loaded through an XComponent
	return GDS3DAdapterInit(env, exports);
}

static napi_module gds3dModule = {
	.nm_version = 1,
	.nm_flags = 0,
	.nm_filename = NULL,
	.nm_register_func = ModuleInit,
	.nm_modname = "gds3d",
	.nm_priv = NULL,
	.reserved = { 0 },
};

extern "C" __attribute__((constructor)) void GDS3DRegisterModule(void)
{
	napi_module_register(&gds3dModule);
}
