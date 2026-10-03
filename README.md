# lattice-toolkit

`lattice-toolkit` is the application-facing lifecycle layer for LatticeDesktop.
It connects `lattice-wayland`, `lattice-ui`, and `lattice-gfx-vulkan` behind a
versioned C API. Public headers expose no Wayland or Vulkan types.

The initial API provides:

- application creation, a single-threaded event loop, quit, and shutdown;
- thread-safe task posting for worker results, delivered on the application
  thread during event dispatch;
- ordinary Wayland toplevel creation and close-request handling;
- backend-neutral output snapshots with logical geometry, scale, name, and
  description;
- UI event translation and logical-size layout for a borrowed
  `lattice-ui` context;
- Vulkan-backed rendering with output scale, surface generations, and
  compositor-paced frame scheduling;
- per-window runtime RGBA images, available from a renderer-ready callback;
- in-window modal UI through the attached context.

The application owns its windows. A window borrows its UI context, which must
remain alive until that window is destroyed. Calls and callbacks run on the
thread that created the application. Destroy windows after `application_run`
returns; window destruction is rejected while the event loop is active.
Worker threads can return results with `lattice_toolkit_application_post_v1`;
posted callbacks run on the application thread. The application must outlive
all threads that may post tasks to it.
Output enumeration is a connection-time snapshot. Output IDs are stable for
that connection; hotplug notifications and refreshed snapshots are not yet
part of the API.
Window creation returns before the compositor configures it; the event loop
initializes rendering after the first configure. Applications can create
additional windows while the event loop is active. Window destruction is
available outside callbacks and after the event loop returns.

Register `lattice_toolkit_window_set_ready_callback_v1` before starting the
event loop to create runtime images after the renderer initializes. Image
creation and updates copy straight-alpha RGBA8 pixels. Image IDs belong to that
window's renderer and can be passed to `lattice_ui_image_create_v1`; decoding
files into pixels can use the separate `lattice-image` library. Decode before
the event loop, then upload the returned RGBA data in the renderer-ready
callback. UI image widgets support contain, cover, and stretch fitting and
accept an accessible name.

The optional showcase in `examples/showcase` exercises toolkit application
bootstrap, windowing, input routing, rendering, and composition with
`lattice-ui` widgets, including switchable views and pointer- and
keyboard-navigable tabs grouped into Text & forms, Choices, and Range & media
pages, plus a Side panel page showing list-driven view switching. Transient
modal toplevels remain a later presentation
option; the initial modal path is drawn and input-filtered inside the existing
window.

## Build from the project-family checkout

Build the dependencies, then configure this project against their uninstalled
Meson metadata so source changes do not require installation:

```sh
meson compile -C ../lattice-render/build
meson compile -C ../lattice-wayland/builddir
meson compile -C ../lattice-gfx-vulkan/build
meson setup ../lattice-ui/builddir --prefix=/usr \
  -Dpkg_config_path="$(realpath ../lattice-render/build/meson-uninstalled)"
meson compile -C ../lattice-ui/builddir
meson setup builddir --prefix=/usr \
  -Dpkg_config_path="$(realpath ../lattice-ui/builddir/meson-uninstalled),$(realpath ../lattice-wayland/builddir/meson-uninstalled),$(realpath ../lattice-gfx-vulkan/build/meson-uninstalled),$(realpath ../lattice-render/build/meson-uninstalled)"
meson compile -C builddir
```

To build and run the Wayland/Vulkan showcase after configuring the libraries:

```sh
meson configure builddir -Dbuild_showcase=true
meson compile -C builddir
./builddir/lattice-toolkit-showcase
```

The showcase is not installed. An alternate font file may be passed as its
first argument.

Consumers can use the Meson/pkg-config `lattice-toolkit` dependency and include
`<lattice/toolkit/toolkit.h>`.
