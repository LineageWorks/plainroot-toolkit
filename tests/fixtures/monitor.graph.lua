return {
  version = 1,
  chart = "cartesian",
  axes = {
    x = { scale = "linear", min = 0, max = 2 },
    y = { scale = "linear", min = 0, max = 10 },
  },
  layers = {
    {
      id = "cpu",
      type = "area",
      baseline = 0,
      data_source = "monitor.cpu.percent",
      action_id = "monitor.cpu.sample.selected",
    },
  },
}
