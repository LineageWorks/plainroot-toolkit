return {
  version = 1,
  chart = "cartesian",
  axes = {
    x = { scale = "linear", min = 0, max = 299 },
    y = { scale = "linear", min = 0, max = 10 },
  },
  layers = {
    {
      id = "long-area",
      type = "area",
      baseline = 0,
      data_source = "monitor.area",
    },
    {
      id = "long-line",
      type = "line",
      data_source = "monitor.line",
    },
    {
      id = "long-bars",
      type = "bar",
      baseline = 0,
      bar_width = 1,
      data_source = "monitor.bar",
    },
  },
}
