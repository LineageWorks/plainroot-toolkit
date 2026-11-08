# Interactive graph demo

`plainroot-toolkit-graph-demo` is a small C++ consumer of `plainroot-graph`.
It renders a sampled sine curve, axes, grid lines, and numeric tick labels
through Canvas2D and the existing UI custom-render contract. Click a marker or
focus the graph and use Left/Right, Home, or End to inspect samples.

Run it from the desktop workspace with:

```sh
just run-graph-demo
```

The graph library owns scales, fitting, tick values, geometry, and hit testing.
Toolkit/UI own the window, semantic theme colors, focus, accessible summary,
and input delivery. The audio visualizer remains on its separate specialized
rendering path.
