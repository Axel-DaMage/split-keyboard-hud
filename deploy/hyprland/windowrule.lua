-- split-keyboard-hud window rule for ~/.config/hypr/hyprland.lua
-- Paste inside the file (e.g. next to the other hl.window_rule calls).
--
-- float  -> renders above tiled windows
-- pin    -> visible on every workspace
-- no_focus / no_follow_mouse / WA_TransparentForMouseEvents -> click-through
-- move   -> bottom-right corner, 18 px margin (monitor-local exprs)
hl.window_rule({
    name  = "split-keyboard-hud",
    match = { class = "^split-keyboard-hud$" },
    float             = true,
    pin               = true,
    no_focus          = true,
    no_initial_focus  = true,
    no_follow_mouse   = true,
    no_anim           = true,
    no_shadow         = true,
    move              = "monitor_w-window_w-18 monitor_h-window_h-18",
})
