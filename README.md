# lattice-toolkit

`lattice-toolkit` is the application-facing lifecycle layer for LatticeDesktop.
It connects `lattice-wayland`, `lattice-ui`, and `lattice-gfx-vulkan` behind a
versioned C API. Public headers expose no Wayland or Vulkan types.

The initial API provides:

- application creation, a single-threaded event loop, quit, and shutdown;
- ordinary Wayland toplevel creation and close-request handling;
- UI event translation and logical-size layout for a borrowed
  `lattice-ui` context;
- Vulkan-backed rendering with output scale, surface generations, and
  compositor-paced frame scheduling;
- in-window modal UI through the attached context.

The application owns its windows. A window borrows its UI context, which must
remain alive until that window is destroyed. Calls and callbacks run on the
thread that created the application. Destroy windows after `application_run`
returns; window destruction is rejected while the event loop is active.
Window creation returns before the compositor configures it; the event loop
initializes rendering after the first configure. Applications can create
additional windows while the event loop is active. Window destruction is
available outside callbacks and after the event loop returns.

The showcase in `lattice-ui/examples/showcase` is the first consumer. Transient
modal toplevels remain a later presentation option; the initial modal path is
drawn and input-filtered inside the existing window.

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

Consumers can use the Meson/pkg-config `lattice-toolkit` dependency and include
`<lattice/toolkit/toolkit.h>`. The showcase can then be configured against this
build directory's `meson-uninstalled` metadata.
