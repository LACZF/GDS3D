/*
 * GDS3D host application entry ability.
 *
 * Copyright (C) 2026 Bertrand Pigeard
 * Copyright (C) 2012 IC-Design Group, University of Twente.
 *
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation; either
 * version 2.1 of the License, or (at your option) any later version.
 */

import { AbilityConstant, ConfigurationConstant, UIAbility, Want } from '@kit.AbilityKit';
import { hilog } from '@kit.PerformanceAnalysisKit';
import { window } from '@kit.ArkUI';
import fs from '@ohos.file.fs';

const DOMAIN = 0x003D;
const TAG = 'Gds3dApp';

export default class EntryAbility extends UIAbility {
  onCreate(want: Want, launchParam: AbilityConstant.LaunchParam): void {
    try {
      this.context.getApplicationContext().setColorMode(ConfigurationConstant.ColorMode.COLOR_MODE_NOT_SET);
    } catch (err) {
      hilog.error(DOMAIN, TAG, 'Failed to set colorMode. Cause: %{public}s', JSON.stringify(err));
    }

    // Copy the bundled example process file and layout from rawfile to
    // the application files directory. They are not loaded at startup:
    // the main page offers them as the "open example" option.
    const filesDir: string = this.context.filesDir;
    const exampleProcess: string = this.copyRawFile('example.txt', `${filesDir}/example.txt`);
    const exampleGds: string = this.copyRawFile('example.gds', `${filesDir}/example.gds`);

    AppStorage.setOrCreate('gds3d_exampleProcessFile', exampleProcess);
    AppStorage.setOrCreate('gds3d_exampleGdsFile', exampleGds);

    // Expose the ability context to the UI: the about dialog uses it to
    // open the project links in the browser
    AppStorage.setOrCreate('gds3d_context', this.context);
  }

  private copyRawFile(rawName: string, dest: string): string {
    try {
      if (!fs.accessSync(dest)) {
        const content: Uint8Array = this.context.resourceManager.getRawFileContentSync(rawName);
        const file = fs.openSync(dest, fs.OpenMode.READ_WRITE | fs.OpenMode.CREATE | fs.OpenMode.TRUNC);
        fs.writeSync(file.fd, content.buffer);
        fs.closeSync(file);
      }
      return dest;
    } catch (err) {
      hilog.error(DOMAIN, TAG, 'Failed to copy rawfile %{public}s: %{public}s',
        rawName, JSON.stringify(err));
      return '';
    }
  }

  onDestroy(): void {
    hilog.info(DOMAIN, TAG, '%{public}s', 'Ability onDestroy');
  }

  onWindowStageCreate(windowStage: window.WindowStage): void {
    hilog.info(DOMAIN, TAG, '%{public}s', 'Ability onWindowStageCreate');

    windowStage.loadContent('pages/Index', (err) => {
      if (err.code) {
        hilog.error(DOMAIN, TAG, 'Failed to load the content. Cause: %{public}s', JSON.stringify(err));
        return;
      }
      hilog.info(DOMAIN, TAG, 'Succeeded in loading the content.');
    });
  }

  onWindowStageDestroy(): void {
    hilog.info(DOMAIN, TAG, '%{public}s', 'Ability onWindowStageDestroy');
  }

  onForeground(): void {
    hilog.info(DOMAIN, TAG, '%{public}s', 'Ability onForeground');
  }

  onBackground(): void {
    hilog.info(DOMAIN, TAG, '%{public}s', 'Ability onBackground');
  }
}
