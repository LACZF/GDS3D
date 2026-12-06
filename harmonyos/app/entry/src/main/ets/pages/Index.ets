/*
 * GDS3D main page: hosts the XComponent surface of the native 3D viewer.
 *
 * Copyright (C) 2026 Bertrand Pigeard
 * Copyright (C) 2012 IC-Design Group, University of Twente.
 *
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation; either
 * version 2.1 of the License, or (at your option) any later version.
 */

import gds3d from 'libgds3d.so';

@Entry
@Component
struct Index {
  build() {
    Column() {
      XComponent({
        id: 'gds3d',
        type: XComponentType.SURFACE,
        libraryname: 'gds3d'
      })
        .id('gds3d_surface')
        .focusable(true)
        .focusOnTouch(true)
        .onLoad(() => {
          const processFile: string = AppStorage.get<string>('gds3d_processFile') ?? '';
          const gdsFile: string = AppStorage.get<string>('gds3d_gdsFile') ?? '';
          if (processFile !== '' && gdsFile !== '') {
            gds3d.start(processFile, gdsFile);
          }
          // Key events are only dispatched to the focused component:
          // grab focus so the native key callback receives them
          try {
            this.getUIContext().getFocusController().requestFocus('gds3d_surface');
          } catch (error) {
            console.error(`requestFocus failed: ${JSON.stringify(error)}`);
          }
        })
        .onDestroy(() => {
          gds3d.stop();
        })
        .width('100%')
        .height('100%')
    }
    .width('100%')
    .height('100%')
  }
}
