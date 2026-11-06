return {
  api_version = 1,
  render = function(ctx, canvas)
    local width = ctx.area.width
    local height = ctx.area.height
    local inset = math.min(28, width * 0.12)
    local track_width = math.max(1, width - 2 * inset)
    local track_height = math.min(12, height * 0.12)
    local track_y = (height - track_height) * 0.5
    local level = math.max(0, math.min(1, ctx.data.level or 0))
    local progress_width = math.max(track_height, track_width * level)
    local radius = math.max(4, math.min(18, height * 0.18))
    local motion = math.sin((ctx.time or 0) * 2.2) * radius * 0.18

    canvas.rect(0, 0, width, height, ctx.theme.colors.surface_container_low, 18)
    canvas.rect(inset, track_y, track_width, track_height,
                ctx.theme.colors.surface_variant, track_height * 0.5)
    canvas.rect(inset, track_y, progress_width, track_height,
                ctx.theme.colors.primary, track_height * 0.5)
    canvas.circle(inset + progress_width, track_y + track_height * 0.5 + motion,
                  radius, ctx.theme.colors.focus)
  end,
}
