return {
  api_version = 1,
  render = function(ctx, canvas)
    local width = ctx.area.width
    local height = ctx.area.height
    canvas.rect(0, 0, width, height, ctx.theme.colors.surface_container_low, 18)
    local inset = math.min(24, width * 0.12, height * 0.16)
    local gap = math.min(12, width * 0.06)
    local block_width = (width - 2 * inset - 2 * gap) / 3
    local block_height = math.min(56, height * 0.42)
    local top = (height - block_height) * 0.5
    local roles = {
      ctx.theme.colors.primary,
      ctx.theme.colors.focus,
      ctx.theme.colors.accent,
    }
    for index = 1, 3 do
      local x = inset + (index - 1) * (block_width + gap)
      canvas.rect(x, top, block_width, block_height, roles[index], 12)
    end
  end,
}
