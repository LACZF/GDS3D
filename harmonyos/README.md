GDS3D for HarmonyOS (OpenHarmony)
=

This directory adds HarmonyOS support to GDS3D, next to the existing `linux/`,
`mac/` and `win32/` platform directories.

On Linux, Mac OS and Windows, GDS3D is a standalone desktop application that
creates its own window (X11, NSOpenGLView or Win32) and renders with desktop
OpenGL. HarmonyOS applications work differently:

* There are no standalone GUI binaries: an application is a HAP package with
  an ArkTS (ArkUI) UI.
* The window surface for native rendering is provided by an ArkUI
  **XComponent** and rendered through **EGL/OpenGL ES 3** (`libEGL.so`,
  `libGLESv3.so`). Desktop OpenGL (the GL 1.x fixed function pipeline used by
  the current renderer) is not available.

Therefore the HarmonyOS port consists of a native NAPI module (`libgds3d.so`)
that implements the GDS3D `WindowManager` interface (`Wm_OHOS`) and plugs into
a thin ArkTS host application.

Directory contents
-

| File                    | Purpose                                                        |
|-------------------------|----------------------------------------------------------------|
| `main.h` / `main.cpp`   | `Wm_OHOS`: the HarmonyOS implementation of the platform layer (EGL context, timers, touch/mouse/key input, GDS file update checks) |
| `gds3d_bridge.h`        | Neutral C interface between the SDK adapter and the engine     |
| `xcomponent_adapter.h/.cpp` | NAPI module: registers the XComponent callbacks, converts SDK events to the bridge types, exports `start()` / `stop()` to ArkTS |
| `gl1compat.h` / `gl1compat.cpp` | OpenGL 1.x fixed function compatibility layer over OpenGL ES 3 (see below) |
| `CMakeLists.txt`        | Build for the OHOS Native SDK (see below)                      |
| `app/`                  | Ready-made ArkTS host application (DevEco Studio project) that builds the installable HAP (see below) |
| `../RunHarmonyOS.sh`    | Helper script to install and launch the built HAP              |

Architecture
-

```
ArkTS host page (XComponent, type: 'surface', libraryname: 'gds3d')
        |
        | NAPI: gds3d.start(processFile, gdsFile, topcell?) / gds3d.stop()
        v
xcomponent_adapter.cpp  --  OH_NativeXComponent callbacks (surface lifecycle,
        |                  touch, mouse, key, vsync frame)
        v
gds3d_bridge.h  --  neutral C API + event structs
        |
        v
main.cpp (Wm_OHOS)  --  WindowManager implementation
        |               EGL/GLES3 surface, event -> engine translation
        v
gdsoglviewer / libgdsto3d / math  (GDS3D engine, as on the other platforms)
```

Why the bridge layer: the OHOS SDK key event header
(`ace/xcomponent/native_xcomponent_key_event.h`) defines a *global C enum*
with generic names (`KEY_A`, `KEY_HOME`, `KEY_F1`, ...) which collides with
the GDS3D `EventKey` enum in `gdsoglviewer/key_list.h`. The two headers can
therefore never be included in the same translation unit. The adapter
(SDK side) and the engine (GDS3D side) are kept in separate translation units
that communicate through the neutral `gds3d_bridge.h` structs.

Input mapping
-

| Gesture / input                    | Engine event (like on Linux/Win32) |
|------------------------------------|------------------------------------|
| Single finger drag                 | Left mouse drag: rotate view       |
| Single finger tap (short, no move) | Left click: select / trace net     |
| Two finger drag                    | Touch pan (engine data 6): grab pan, the scene follows the fingers in the screen plane |
| Two finger pinch out / in          | Zoom in / out (camera forward / backward) |
| Two finger twist                   | Rotate the layout in the screen plane (engine data 7) |
| Mouse (HarmonyOS PC, 2-in-1)       | Directly mapped to mouse events    |
| Keyboard (XComponent key events)   | Translated to `EventKey`           |

Keyboard note: an XComponent does not receive key events unless it has focus
and the soft keyboard requirement is not set; on touch devices on-screen
controls in the ArkTS host (e.g. buttons calling `gds3d` key helpers) are an
alternative.

The OpenGL 1.x compatibility layer
-

The desktop renderer uses the GL 1.x fixed function pipeline: matrix
stacks, immediate mode (`glBegin`/`glEnd`), client vertex arrays
(`glVertexPointer`), one light with color material, exponential fog and
flat shading. OpenGL ES 3 has none of these.

`gl1compat.h`/`gl1compat.cpp` emulate the used fixed function subset on
top of OpenGL ES 3, so all shared GDS3D sources compile and render
unchanged:

* Matrix stacks and transformations are tracked on the CPU; the combined
  modelview-projection matrix is uploaded per draw call.
* Immediate mode is collected into a client array and streamed through a
  scratch VBO at `glEnd`. `GL_QUADS` are converted to triangles, and
  `glPolygonMode(GL_LINE)` (wireframe) converts triangle indices to line
  indices on the fly.
* Fixed function lighting (single light `GL_LIGHT0`, `GL_COLOR_MATERIAL`),
  fog (`GL_EXP`/`GL_EXP2`/linear) and flat/smooth shading are implemented
  in a single GLSL ES 3.00 shader pair. Flat shading uses the `flat`
  interpolation qualifier (provoking vertex), which matches the desktop
  behaviour the engine relies on: `Renderer::emitTriangles()` only stores
  a normal on the last vertex of each triangle.
* The ARB/EXT extension entry points used by `renderer.cpp` (VBOs, FBOs,
  multisample renderbuffers, framebuffer blits) are core in OpenGL ES 3;
  `Renderer::loadGLExtensions()` assigns the core functions directly and
  `Renderer::init()` forces `enableVBO`/`enableFBO` on.
* Display lists are compiled-out stubs: `renderer.cpp` only uses them
  when VBOs are unavailable, and VBOs always exist on OpenGL ES 3.
* `glReadPixels(GL_RGB, ...)` (screenshots) is converted to
  `GL_RGBA`/`GL_UNSIGNED_BYTE` readback, which is what OpenGL ES 3
  guarantees.

The layer is included from `gdsoglviewer/renderer.h` under `__OHOS__`
(the only place `gl.h` is included in the engine) and remaps the four
entry points that collide with OpenGL ES 3 core (`glEnable`,
`glDisable`, `glDrawElements`, `glReadPixels`) with preprocessor
defines.

Porting status
-

The complete engine (platform layer, fixed function compatibility layer
and all shared GDS3D sources) compiles and links against the OHOS
Native SDK (API 26, `aarch64-linux-ohos`) into `libgds3d.so`.

Known limitations:

* `render_text()` in `main.cpp` is still a stub: OpenGL ES has no display
  list bitmap fonts (`glRasterPos`/`glCallLists`). Text rendering (cell
  labels, the legend, the status bar) needs a texture atlas based font
  renderer as a follow-up.
* Wireframe mode (`glPolygonMode(GL_LINE)`) is implemented, but line
  width beyond 1 pixel is limited by the OpenGL ES implementation
  (`glLineWidth` wide lines are commonly unsupported).
* An XComponent does not receive key events unless it has focus; on
  touch devices on-screen controls in the ArkTS host (e.g. buttons
  calling `gds3d` key helpers) are an alternative.

Notes for the renderer port:

* `gdsoglviewer/renderer.h` includes `../harmonyos/gl1compat.h` under
  `__OHOS__` instead of `<GL/gl.h>`.
* The engine key enum (`key_list.h`) and the SDK key enum collide; keep
  SDK headers out of engine translation units and extend `gds3d_bridge.h`
  if more SDK event types are needed.

Building
-

Standalone (command line, OHOS Native SDK):

        cmake -DCMAKE_TOOLCHAIN_FILE=$OHOS_NDK/build/cmake/ohos.toolchain.cmake \
              -DOHOS_ARCH=arm64-v8a -DOHOS_PLATFORM=OHOS -DOHOS_STL=c++_shared \
              -B build -S .
        cmake --build build

The default (`-DGDS3D_BUILD_RENDERER=ON`) builds the full module
including the shared GDS3D sources, like `make -C linux` does.
`-DGDS3D_BUILD_RENDERER=OFF` builds only the platform layer and links
it as a scaffold (with `-z undefs`); such a module references the
engine symbols and is only useful as a development tool.

Integrating into a HarmonyOS application
-

A ready-made host application lives in `app/` (DevEco Studio project,
API 26, bundle `com.example.GDS3D`):

| Path                              | Purpose                                                  |
|-----------------------------------|----------------------------------------------------------|
| `app/entry/src/main/cpp/CMakeLists.txt` | Native build: pulls in this directory via `add_subdirectory` |
| `app/entry/src/main/cpp/types/libgds3d/` | TypeScript declarations for `libgds3d.so` (`start`/`stop`) |
| `app/entry/src/main/ets/entryability/EntryAbility.ets` | Copies the bundled rawfiles (`example.txt`, `example.gds`) to `filesDir` on first start |
| `app/entry/src/main/ets/pages/Index.ets` | Hosts the XComponent and calls `gds3d.start()` |
| `app/entry/src/main/resources/rawfile/` | Example process file and layout bundled in the HAP |

Build the installable HAP from the command line:

        (cd app && devecocli build)      # or: open app/ in DevEco Studio

From the repository root, `./BuildHarmonyOS.sh [debug|release]` builds
either the debug-signed HAP (default) or the release-signed HAP and APP
package for AppGallery upload. `./BuildHarmonyOS.sh run` additionally
installs and launches the debug build on this computer, like Run
(Shift+F10) in DevEco Studio. It requires wireless debugging enabled
once: Settings -> System -> Developer options -> Wireless debugging.

The signed HAP is written to:

        app/entry/build/default/outputs/default/entry-default-signed.hap

Signing is described in the "Signing the application" section below.

Install and launch on a connected device:

        ../RunHarmonyOS.sh

The module name registered with NAPI is `gds3d` and must match the
`libraryname` of the XComponent. To integrate the module into another
application instead, add to its `src/main/cpp/CMakeLists.txt`:

        add_subdirectory(<path to GDS3D>/harmonyos gds3d)

Signing the application (debug and release)
-

`app/build-profile.json5` holds the signing configuration. It is **not
part of the repository** because it contains machine-local signing
material (see `.gitignore`); a fresh clone must recreate it at
`app/build-profile.json5`. Use this template:

```json5
{
  "app": {
    "signingConfigs": [
      {
        "name": "default",
        "type": "HarmonyOS",
        "material": {
          "certpath": "<path to certificate .cer>",
          "keyAlias": "<key alias inside the .p12 keystore>",
          "keyPassword": "<key password>",
          "profile": "<path to profile .p7b>",
          "signAlg": "SHA256withECDSA",
          "storeFile": "<path to keystore .p12>",
          "storePassword": "<keystore password>"
        }
      }
    ],
    "products": [
      {
        "name": "default",
        "signingConfig": "default",
        "targetSdkVersion": "26.0.0",
        "compatibleSdkVersion": "26.0.0",
        "runtimeOS": "HarmonyOS",
        "buildOption": {
          "strictMode": {
            "caseSensitiveCheck": true,
            "useNormalizedOHMUrl": true
          }
        }
      }
    ],
    "buildModeSet": [
      { "name": "debug" },
      { "name": "release" }
    ]
  },
  "modules": [
    {
      "name": "entry",
      "srcPath": "./entry",
      "targets": [
        {
          "name": "default",
          "applyToProducts": [ "default" ]
        }
      ]
    }
  ]
}
```

### Debug signing (development and testing)

1. Log in once per machine:

        devecocli auth login

2. From `app/`, generate local debug signing material (local `.p12`
   keystore, cloud debug certificate and profile under `~/.ohos/config/`);
   it also fills the `signingConfigs` entry of `app/build-profile.json5`
   automatically:

        devecocli signature generate

   DevEco Studio equivalent: File → Project Structure → Signing Configs →
   check "Automatically generate signature".

3. Build the debug-signed HAP:

        devecocli build

### Release signing (AppGallery distribution)

1. Prerequisites: a verified Huawei developer account
   (https://developer.huawei.com/) and an app created in AppGallery
   Connect. Release bundle names starting with `com.example.` cannot be
   published: change `bundleName` in `app/AppScope/app.json5` to the
   registered name and rebuild.

2. Generate the key pair and certificate request: DevEco Studio →
   Build → Generate Key and CSR. This produces the `.p12` keystore and
   the `.csr` request file. Note the key alias and both passwords.

3. AppGallery Connect → Users and permissions (用户与访问) → Certificates:
   create a new certificate of type **release**, upload the `.csr` and
   download the `.cer` file.

4. AppGallery Connect → Users and permissions (用户与访问) → Profiles:
   create a new **release** profile for the app, select the release
   certificate from step 3 and download the `.p7b` file.

5. Fill the `signingConfigs` entry of `app/build-profile.json5` with the
   release material: `certpath` = the `.cer`, `profile` = the `.p7b`,
   `storeFile` = the `.p12`, plus `keyAlias`/`keyPassword`/`storePassword`
   from step 2.

6. Build the release artifacts:

        devecocli build --build-mode release    # signed release HAP
        devecocli build --product default       # .app package for AGC upload

Notes:

* Each developer account is limited to 3 release certificates and 3
  release profiles.
* Make sure `buildOption.debuggable` is absent or `false`; a debuggable
  package is rejected by AppGallery.
* AppGallery takes the whole product bundle (`.app`) for publication,
  not a single HAP.
