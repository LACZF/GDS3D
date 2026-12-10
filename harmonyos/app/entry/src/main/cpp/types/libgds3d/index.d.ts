/**
 * GDS3D native module (libgds3d.so).
 *
 * start() loads the given process file and GDS file into the 3D viewer.
 * The surface is provided by the XComponent with libraryname 'gds3d';
 * if the surface does not exist yet, rendering starts when it is created.
 *
 * @param processFile path of the process file (tech file)
 * @param gdsFile path of the GDSII layout file
 * @param topcell optional top cell name to show
 * @returns true when the viewer has been started
 */
export const start: (processFile: string, gdsFile: string, topcell?: string) => boolean;

/**
 * Stop the viewer and release the rendering resources.
 */
export const stop: () => void;

/**
 * Report a touchpad pinch gesture increment (ArkUI PinchGesture).
 * The native side accumulates the increments and zooms the viewer:
 * positive values zoom in, negative values zoom out.
 *
 * @param scaleDelta scale increment since the previous call
 */
export const pinch: (scaleDelta: number) => void;

/**
 * Step the per layer display of the viewer: a positive direction
 * shows the first hidden layer, a negative one hides the last shown
 * layer (same as Ctrl + mouse wheel).
 *
 * @param direction 1 to show one more layer, -1 to hide one layer
 */
export const layerStep: (direction: number) => void;

/**
 * Recenter the view on the layout center without changing the
 * viewing angle or the zoom.
 */
export const centerView: () => void;

/**
 * Reset the whole display to the startup default: viewing angle,
 * zoom and position.
 */
export const resetView: () => void;

/**
 * Show / hide the in-app help window (the keymap overlay, same as the
 * F1 key).
 */
export const help: () => void;

/**
 * Synthesize a keyboard event for the viewer, same path as the native
 * XComponent key callback: lets the file menu trigger the keyboard
 * shortcuts on devices without a keyboard. Send a key down (0) then a
 * key up (1) for a full key press.
 *
 * Key codes of the viewer shortcuts:
 *   2097 F8  screenshot            2032 P   performance monitor
 *   2028 L   legend                2021 E   exploded view
 *   2022 F   GMSH .geo export      2027 K   ruler
 *   2024 H   highlight tracing     2036 T   top cell selection
 *   2070 Esc exit UI modes
 *
 * @param action 0 = key down, 1 = key up
 * @param keycode HarmonyOS key code of the key
 */
export const key: (action: number, keycode: number) => void;

/**
 * Register a listener called with the sandbox path of every screenshot
 * saved by the viewer (F8), so the UI can copy it into the system
 * photo gallery.
 *
 * @param callback called with the absolute path of the saved image
 */
export const onScreenshot: (callback: (path: string) => void) => void;

/**
 * Register a listener called with the sandbox path of every GMSH .geo
 * file exported by the viewer (F key), so the UI can save it through
 * the document save picker.
 *
 * @param callback called with the absolute path of the exported file
 */
export const onExport: (callback: (path: string) => void) => void;

/**
 * Register a listener called with the export progress in percent
 * (0-100) while the viewer writes a GMSH .geo file (F key), so the
 * UI can show a progress indication. The export of a large layout
 * takes a while: without the progress feedback pressing F looks
 * like nothing happens.
 *
 * @param callback called with the progress percent (0-100)
 */
export const onExportProgress: (callback: (percent: number) => void) => void;
