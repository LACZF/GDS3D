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
