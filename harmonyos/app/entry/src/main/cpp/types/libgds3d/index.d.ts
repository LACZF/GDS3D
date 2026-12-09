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
 * Show / hide the in-app help window (the keymap overlay, same as
 * the F1 key).
 */
export const help: () => void;

/**
 * Register a listener called with the sandbox path of every screenshot
 * saved by the viewer (F8), so the UI can copy it into the system
 * photo gallery.
 *
 * @param callback called with the absolute path of the saved image
 */
export const onScreenshot: (callback: (path: string) => void) => void;
