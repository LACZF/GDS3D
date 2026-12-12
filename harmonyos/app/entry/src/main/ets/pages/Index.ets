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
import { picker, fileUri } from '@kit.CoreFileKit';
import { photoAccessHelper } from '@kit.MediaLibraryKit';
import fs from '@ohos.file.fs';
import { bundleManager, common } from '@kit.AbilityKit';
import { BusinessError } from '@kit.BasicServicesKit';

// About dialog: application introduction with the upstream project and
// the open source repository (links open in the system browser)
@CustomDialog
struct AboutDialog {
  // Injected by the framework when the dialog is opened
  controller: CustomDialogController
  version: string = '';

  aboutToAppear(): void {
    try {
      const info: bundleManager.BundleInfo =
        bundleManager.getBundleInfoForSelfSync(bundleManager.BundleFlag.GET_BUNDLE_INFO_DEFAULT);
      this.version = info.versionName;
    } catch (error) {
      console.error(`getBundleInfoForSelfSync failed: ${JSON.stringify(error)}`);
    }
  }

  private openLink(url: string): void {
    const context: common.UIAbilityContext | undefined =
      AppStorage.get<common.UIAbilityContext>('gds3d_context');
    if (!context) {
      return;
    }
    context.openLink(url, { appLinkingOnly: false }).catch((error: BusinessError) => {
      console.error(`openLink failed: code=${error.code} message=${error.message}`);
    });
  }

  build() {
    Column({ space: 16 }) {
      Column({ space: 4 }) {
        Text('芯立方')
          .fontSize(24)
          .fontWeight(FontWeight.Bold)
        Text(this.version === '' ? 'GDSII 芯片版图 3D 查看器' : `GDSII 芯片版图 3D 查看器 · v${this.version}`)
          .fontSize(14)
      }

      Text('芯立方将 GDSII 格式的集成电路版图文件渲染为直观的三维立体结构，'
        + '支持图层显示控制、缩放平移、视角旋转与一键定位，'
        + '帮助工程师高效浏览与分析芯片版图。')
        .fontSize(14)
        .lineHeight(22)

      Divider()

      Column({ space: 4 }) {
        Text('基于开源项目 GDS3D 开发（LGPL）：')
          .fontSize(14)
        Text('https://github.com/trilomix/GDS3D.git')
          .fontSize(14)
          .fontColor('#FF0A59F7')
          .decoration({ type: TextDecorationType.Underline, color: '#660A59F7' })
          .onClick(() => {
            this.openLink('https://github.com/trilomix/GDS3D.git');
          })
          .margin({ bottom: 8 })
        Text('开源路径：')
          .fontSize(14)
        Text('https://github.com/LACZF/GDS3D.git')
          .fontSize(14)
          .fontColor('#FF0A59F7')
          .decoration({ type: TextDecorationType.Underline, color: '#660A59F7' })
          .onClick(() => {
            this.openLink('https://github.com/LACZF/GDS3D.git');
          })
      }
      .alignItems(HorizontalAlign.Start)
      .width('100%')

      Button('关闭')
        .width(96)
        .onClick(() => {
          this.controller.close();
        })
    }
    .padding(24)
    .width(360)
    .alignItems(HorizontalAlign.Center)
  }
}

@Entry
@Component
struct Index {
  // Scale reported by the previous PinchGesture update (1.0 at gesture start)
  private lastPinchScale: number = 1.0;

  // About dialog (opened from the file menu)
  aboutDialogController: CustomDialogController = new CustomDialogController({
    builder: AboutDialog(),
    autoCancel: true,
    alignment: DialogAlignment.Center
  });

  // Open the system document picker and return the URI of the selected
  // file, or '' when the user cancelled
  private async pickDocument(suffixes: string[]): Promise<string> {
    const context = this.getUIContext().getHostContext();
    if (!context) {
      return '';
    }
    const docPicker = new picker.DocumentViewPicker(context);
    const uris: string[] = await docPicker.select({ fileSuffixFilters: suffixes });
    if (uris.length === 0) {
      return '';
    }
    return uris[0];
  }

  // Copy the picked file from its URI into the application sandbox,
  // where the native viewer reads it. Returns the sandbox path.
  private copyToSandbox(uri: string, destName: string): string {
    const context = this.getUIContext().getHostContext();
    if (!context) {
      return '';
    }
    const dest: string = `${context.filesDir}/${destName}`;
    let src: fs.File | null = null;
    let dst: fs.File | null = null;
    try {
      src = fs.openSync(uri, fs.OpenMode.READ_ONLY);
      dst = fs.openSync(dest, fs.OpenMode.READ_WRITE | fs.OpenMode.CREATE | fs.OpenMode.TRUNC);
      fs.copyFileSync(src.fd, dst.fd);
    } catch (error) {
      console.error(`copyToSandbox failed: ${JSON.stringify(error)}`);
      return '';
    } finally {
      this.closeFile(src);
      this.closeFile(dst);
    }
    return dest;
  }

  // Close a file opened by copyToSandbox; by the time we get here the
  // copy has already succeeded or failed, so a close error must not
  // overwrite its result
  private closeFile(file: fs.File | null): void {
    if (!file) {
      return;
    }
    try {
      fs.closeSync(file);
    } catch (error) {
      console.error(`closeFile failed: ${JSON.stringify(error)}`);
    }
  }

  // Stop the viewer and start it again with the files from AppStorage
  private restartViewer(): void {
    gds3d.stop();
    const processFile: string = AppStorage.get<string>('gds3d_processFile') ?? '';
    const gdsFile: string = AppStorage.get<string>('gds3d_gdsFile') ?? '';
    if (processFile !== '' && gdsFile !== '') {
      gds3d.start(processFile, gdsFile);
    }
    // The key callbacks need the focus back on the XComponent
    try {
      this.getUIContext().getFocusController().requestFocus('gds3d_surface');
    } catch (error) {
      console.error(`requestFocus failed: ${JSON.stringify(error)}`);
    }
  }

  // Whether Ctrl is currently held (BaseEvent.getModifierKeyState, API 12).
  // Ctrl + wheel is synthesized as a pinch gesture by ArkUI: used to
  // ignore that synthesized pinch, the wheel itself toggles layers.
  private ctrlHeld(event: GestureEvent): boolean {
    try {
      return event.getModifierKeyState !== undefined && event.getModifierKeyState(['Ctrl']);
    } catch (error) {
      return false;
    }
  }

  // Open the bundled example layout (copied from rawfile by EntryAbility)
  private openExample(): void {
    const processFile: string = AppStorage.get<string>('gds3d_exampleProcessFile') ?? '';
    const gdsFile: string = AppStorage.get<string>('gds3d_exampleGdsFile') ?? '';
    if (processFile === '' || gdsFile === '') {
      return;
    }
    AppStorage.setOrCreate('gds3d_processFile', processFile);
    AppStorage.setOrCreate('gds3d_gdsFile', gdsFile);
    this.restartViewer();
  }

  // Synthesize a full key press (down + up) for the native viewer:
  // lets the file menu trigger the keyboard shortcuts on devices
  // without a keyboard. The key codes are documented in the libgds3d
  // type declaration (F8 = 2097, P = 2032, L = 2028, E = 2021,
  // F = 2022, K = 2027, H = 2024, T = 2036).
  private sendKey(keycode: number): void {
    gds3d.key(0, keycode);
    gds3d.key(1, keycode);
  }

  // Startup question: open the bundled example or pick files
  private showStartupDialog(): void {
    this.getUIContext().showAlertDialog({
      title: '芯立方',
      message: '打开示例版图，或选择 GDS / Tech 文件？',
      autoCancel: true,
      primaryButton: {
        value: '打开示例',
        action: () => {
          this.openExample();
        }
      },
      secondaryButton: {
        value: '选择文件',
        action: () => {
          this.openGdsFile();
        }
      },
      cancel: () => {
        // Leave the viewer empty; the menu reopens the options
      }
    });
  }

  private async openGdsFile(): Promise<void> {
    try {
      const uri: string = await this.pickDocument(['.gds', '.GDS']);
      if (uri === '') {
        return;
      }
      AppStorage.setOrCreate('gds3d_gdsFile', this.copyToSandbox(uri, 'layout.gds'));
      // No tech file yet (startup): ask for it before the viewer starts
      const techFile: string = AppStorage.get<string>('gds3d_processFile') ?? '';
      if (techFile === '') {
        await this.openTechFile();
        return;
      }
      this.restartViewer();
    } catch (error) {
      console.error(`openGdsFile failed: ${JSON.stringify(error)}`);
    }
  }

  private async openTechFile(): Promise<void> {
    try {
      const uri: string = await this.pickDocument(['.txt', '.TXT']);
      if (uri === '') {
        return;
      }
      AppStorage.setOrCreate('gds3d_processFile', this.copyToSandbox(uri, 'tech.txt'));
      this.restartViewer();
    } catch (error) {
      console.error(`openTechFile failed: ${JSON.stringify(error)}`);
    }
  }

  // GMSH .geo export progress reported by the native engine, -1 when
  // no export is running (drives the progress overlay)
  @State exportProgress: number = -1;

  // Register the screenshot and geo export listeners: the native engine
  // reports the sandbox path of every F8 capture (copied to the gallery)
  // and of every F key GMSH export (saved through the document picker).
  // The export progress drives an overlay: the export of a large layout
  // takes a while and without feedback pressing F looks broken.
  aboutToAppear(): void {
    gds3d.onScreenshot((path: string) => {
      this.saveToGallery(path);
    });
    gds3d.onExport((path: string) => {
      this.exportProgress = -1;
      this.saveGeoFile(path);
    });
    gds3d.onExportProgress((percent: number) => {
      this.exportProgress = percent;
    });
  }

  // Ask the user where to save an exported GMSH .geo file: the
  // document save picker pops the system save dialog (no permission is
  // needed in module.json5) and the file content is copied into the
  // returned URI
  private async saveGeoFile(path: string): Promise<void> {
    const name: string = path.substring(path.lastIndexOf('/') + 1);
    try {
      const context = this.getUIContext().getHostContext();
      if (!context) {
        return;
      }
      const savePicker: picker.DocumentViewPicker = new picker.DocumentViewPicker(context);
      const uris: Array<string> = await savePicker.save({
        newFileNames: [name]
      } as picker.DocumentSaveOptions);
      if (uris.length === 0) {
        // The user cancelled the save; the file stays in the sandbox
        return;
      }
      const src = fs.openSync(path, fs.OpenMode.READ_ONLY);
      const dst = fs.openSync(uris[0], fs.OpenMode.READ_WRITE | fs.OpenMode.CREATE);
      fs.copyFileSync(src.fd, dst.fd);
      fs.closeSync(src);
      fs.closeSync(dst);
      this.showToast('已导出 GEO 文件');
    } catch (error) {
      console.error(`saveGeoFile failed: ${JSON.stringify(error)}`);
      this.showToast('导出 GEO 文件失败，文件保留在应用目录');
    }
  }

  // Ask the user to save a screenshot into the system photo gallery:
  // showAssetsCreationDialog (API 12) pops the system save
  // authorization dialog and returns the created media URIs; the file
  // content must then be copied into the returned URI by the app
  // itself (no permission is needed in module.json5)
  private async saveToGallery(path: string): Promise<void> {
    const context = this.getUIContext().getHostContext();
    if (!context) {
      return;
    }
    try {
      const helper: photoAccessHelper.PhotoAccessHelper =
        photoAccessHelper.getPhotoAccessHelper(context);
      const configs: Array<photoAccessHelper.PhotoCreationConfig> = [
        {
          title: 'GDS3D',
          fileNameExtension: 'png',
          photoType: photoAccessHelper.PhotoType.IMAGE
        }
      ];
      const created: Array<string> = await helper.showAssetsCreationDialog(
        [fileUri.getUriFromPath(path)], configs);
      if (created.length === 0) {
        // The user cancelled the save; the file stays in the sandbox
        return;
      }
      // Copy the sandbox screenshot into the created media asset
      const src = fs.openSync(path, fs.OpenMode.READ_ONLY);
      const dst = fs.openSync(created[0], fs.OpenMode.READ_WRITE | fs.OpenMode.CREATE);
      fs.copyFileSync(src.fd, dst.fd);
      fs.closeSync(src);
      fs.closeSync(dst);
      this.showToast('截图已保存到图片库');
    } catch (error) {
      console.error(`saveToGallery failed: ${JSON.stringify(error)}`);
      this.showToast('保存到图片库失败，截图保留在应用目录');
    }
  }

  private showToast(message: string): void {
    try {
      this.getUIContext().getPromptAction().showToast({ message: message, duration: 3000 });
    } catch (error) {
      console.error(`showToast failed: ${JSON.stringify(error)}`);
    }
  }

  build() {
    Stack({ alignContent: Alignment.TopEnd }) {
      XComponent({
        id: 'gds3d',
        type: XComponentType.SURFACE,
        libraryname: 'gds3d'
      })
        .id('gds3d_surface')
        .focusable(true)
        .focusOnTouch(true)
        .onLoad(() => {
          // Key events are only dispatched to the focused component:
          // grab focus so the native key callback receives them
          try {
            this.getUIContext().getFocusController().requestFocus('gds3d_surface');
          } catch (error) {
            console.error(`requestFocus failed: ${JSON.stringify(error)}`);
          }
          // No default layout at startup: ask the user to open the
          // bundled example or to pick the GDS and tech files (the GDS
          // picker chains to the tech picker while no tech file is
          // selected). Cancelling leaves the viewer empty; the menu
          // reopens the options.
          this.showStartupDialog();
        })
        .onDestroy(() => {
          gds3d.stop();
        })
        // Touchpad pinch is not delivered through the native axis callback
        // on this device: catch it with an ArkUI gesture and forward the
        // scale increments to the native viewer.
        // Ctrl + mouse wheel is also synthesized as a pinch gesture by
        // ArkUI (see BaseEvent.axisVertical in the SDK docs): the wheel
        // itself toggles layers through the axis path, so the
        // synthesized pinch must not zoom.
        // Bound with parallelGesture: a normal gesture binding takes part
        // in the ArkUI gesture arbitration and on phones / tablets can
        // claim the touch screen stream, canceling the native XComponent
        // touch dispatch (no zoom / pan / rotate at all). A parallel
        // gesture recognizes without competing, so the native touch path
        // keeps every touch screen event.
        .parallelGesture(
          PinchGesture({ fingers: 2 })
            .onActionStart(() => {
              // Only reset the scale baseline; no event data needed
              this.lastPinchScale = 1.0;
            })
            .onActionUpdate((event: GestureEvent) => {
              const delta: number = event.scale - this.lastPinchScale;
              this.lastPinchScale = event.scale;
              if (Math.abs(delta) <= 0.001) {
                return;
              }
              // Touchscreen two finger pinches are handled by the native
              // touch path (camera move), only touchpad pinches zoom here
              if (event.source === SourceType.TouchScreen) {
                return;
              }
              if (this.ctrlHeld(event)) {
                return;
              }
              gds3d.pinch(delta);
            })
            .onActionEnd(() => {
              this.lastPinchScale = 1.0;
            })
        )
        .width('100%')
        .height('100%')

      // File menu overlay
      Button('☰')
        .fontSize(20)
        .fontColor(Color.White)
        .width(44)
        .height(44)
        .margin(12)
        .backgroundColor('#66000000')
        .focusable(false)
        .bindMenu([
          {
            value: '打开示例',
            action: () => {
              this.openExample();
            }
          },
          {
            value: '打开 GDS 文件',
            action: () => {
              this.openGdsFile();
            }
          },
          {
            value: '打开 Tech 文件',
            action: () => {
              this.openTechFile();
            }
          },
          {
            value: '截图（F8）',
            action: () => {
              this.sendKey(2097);
            }
          },
          {
            value: '导出 GEO（F）',
            action: () => {
              this.sendKey(2022);
            }
          },
          {
            value: '选择顶层单元（T）',
            action: () => {
              this.sendKey(2036);
            }
          },
          {
            value: '爆炸视图（E）',
            action: () => {
              this.sendKey(2021);
            }
          },
          {
            value: '高亮追踪（H）',
            action: () => {
              this.sendKey(2024);
            }
          },
          {
            value: '测量标尺（K）',
            action: () => {
              this.sendKey(2027);
            }
          },
          {
            value: '图例（L）',
            action: () => {
              this.sendKey(2028);
            }
          },
          {
            value: '性能监控（P）',
            action: () => {
              this.sendKey(2032);
            }
          },
          {
            value: '帮助',
            action: () => {
              gds3d.help();
            }
          },
          {
            value: '关于',
            action: () => {
              this.aboutDialogController.open();
            }
          }
        ])

      // Per layer display stepping, same as Ctrl + mouse wheel
      Column({ space: 12 }) {
        Button('＋层')
          .fontSize(16)
          .fontColor(Color.White)
          .width(56)
          .height(44)
          .padding({ left: 2, right: 2 })
          .backgroundColor('#66000000')
          .focusable(false)
          .onClick(() => {
            gds3d.layerStep(1);
          })

        Button('−层')
          .fontSize(16)
          .fontColor(Color.White)
          .width(56)
          .height(44)
          .padding({ left: 2, right: 2 })
          .backgroundColor('#66000000')
          .focusable(false)
          .onClick(() => {
            gds3d.layerStep(-1);
          })

        Button('定位')
          .fontSize(16)
          .fontColor(Color.White)
          .width(56)
          .height(44)
          .padding({ left: 2, right: 2 })
          .backgroundColor('#66000000')
          .focusable(false)
          .onClick(() => {
            gds3d.centerView();
          })

        Button('复位')
          .fontSize(16)
          .fontColor(Color.White)
          .width(56)
          .height(44)
          .padding({ left: 2, right: 2 })
          .backgroundColor('#66000000')
          .focusable(false)
          .onClick(() => {
            gds3d.resetView();
          })
      }
      .margin({ top: 68, right: 12 })

      // F key GMSH export progress overlay: the export of a large
      // layout runs for a while, show the progress so pressing F does
      // not look like nothing happens. The full size wrapper centers
      // the box at the bottom; HitTestMode.None lets every touch pass
      // through to the 3D view below.
      if (this.exportProgress >= 0 && this.exportProgress < 100) {
        Column() {
          Column({ space: 10 }) {
            Text('正在导出 GEO 文件…')
              .fontSize(15)
              .fontColor(Color.White)
            Progress({ value: this.exportProgress, total: 100, type: ProgressType.Linear })
              .width(260)
              .color(Color.White)
            Text(`${this.exportProgress}%`)
              .fontSize(13)
              .fontColor(Color.White)
          }
          .padding(16)
          .borderRadius(12)
          .backgroundColor('#B3000000')
          .alignItems(HorizontalAlign.Center)
        }
        .width('100%')
        .height('100%')
        .justifyContent(FlexAlign.End)
        .alignItems(HorizontalAlign.Center)
        .padding({ bottom: 56 })
        .hitTestBehavior(HitTestMode.None)
      }
    }
    .width('100%')
    .height('100%')
  }
}
