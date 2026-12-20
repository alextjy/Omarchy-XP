-- Called once from the taskbar, in Hyprland's Lua context. The IDs are the
-- occupied slots from the dragged group towards the drop target, in order.
return function(ids)
  if #ids < 2 or not hl.dsp.workspace.change_id then return end

  local slots, tagged = {}, {}
  local prefix = "omarchy-minimized-from-"
  for _, id in ipairs(ids) do
    if id <= 0 or slots[id] then return end
    slots[id] = true
    tagged[id] = hl.get_windows({ tag = prefix .. id })
    -- A minimized group may have outlived its numbered workspace.
    if not hl.get_workspace(id) and #tagged[id] == 0 then return end
  end

  local spare = 1
  while slots[spare] or hl.get_workspace(spare) do spare = spare + 1 end

  -- Renumber the workspace itself so tiling, focus, floating positions
  -- and all of its dialogs travel together. Keep a rollback log because
  -- change_id refuses a destination that is already in use.
  local moves = {}
  local function change(from, to)
    local ws = hl.get_workspace(from)
    if not ws then return end
    hl.dispatch(hl.dsp.workspace.change_id({ workspace = tostring(from), id = to }))
    if ws.id ~= to then error("Luna: could not renumber workspace " .. from) end
    table.insert(moves, { from = from, to = to })
  end
  local ok, err = pcall(function()
    change(ids[1], spare)
    for i = 2, #ids do change(ids[i], ids[i - 1]) end
    change(spare, ids[#ids])
  end)
  if not ok then
    for i = #moves, 1, -1 do
      local move = moves[i]
      hl.dispatch(hl.dsp.workspace.change_id({ workspace = tostring(move.to), id = move.from }))
    end
    error(err)
  end

  -- Use the original membership for every tag, even when both groups
  -- have minimized windows. A freshly added tag must not be moved twice.
  for i, id in ipairs(ids) do
    local destination = ids[i - 1] or ids[#ids]
    for _, window in ipairs(tagged[id]) do
      hl.dispatch(hl.dsp.window.tag({ window = window, tag = "-" .. prefix .. id }))
      hl.dispatch(hl.dsp.window.tag({ window = window, tag = "+" .. prefix .. destination }))
    end
  end
end
