-- Lua Clock sample widget for dynamic-island.
-- The script has no os, io, package, debug, load or coroutine. It only talks to the
-- host through the `island` table.

local clicks = 0

function refresh()
    island.set({
        title = "Lua Clock",
        value = island.clock(),
        detail = clicks .. " clicks",
        symbol = "clock",
        on = clicks % 2 == 1,
    })
end

function click()
    clicks = clicks + 1
    refresh()
end

function action(id)
    if id == "reset" then
        clicks = 0
        refresh()
    end
end

refresh()
