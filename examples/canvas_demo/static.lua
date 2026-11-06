return {
  api_version = 1,
  render = function(ctx, canvas)
    local width = ctx.area.width
    local height = ctx.area.height
    canvas.rect(0, 0, width, height, ctx.theme.colors.surface_container_low, 18)
    local inset = math.min(24, width * 0.12, height * 0.16)
    local gap = math.min(12, width * 0.06)
    local block_width = math.max(1, (width - 2 * inset - gap) / 2)
    local block_height = math.min(28, height * 0.22)
    local top = height - block_height - inset * 0.5
    canvas.text("headline", inset, math.min(34, height * 0.28),
                ctx.theme.colors.text_primary)
    local mark_size = math.min(40, height * 0.34, width * 0.2)
    canvas.image("mark", width - inset - mark_size,
                 height - inset - mark_size, mark_size, mark_size)
    local roles = {
      ctx.theme.colors.primary,
      ctx.theme.colors.focus,
      ctx.theme.colors.accent,
    }
    for index = 1, 2 do
      local x = inset + (index - 1) * (block_width + gap)
      canvas.rect(x, top, block_width, block_height, roles[index], 12)
    end
  end,
}
