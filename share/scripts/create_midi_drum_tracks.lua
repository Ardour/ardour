ardour {
    ["type"] = "EditorAction",
    name = "Create MIDI Drum Tracks",
    author = "Toni Link",
    description = [[Creates tracks with representative drum names. Based on the original script by PSmith.]]
}

function factory () return function ()
    local names = {
        "Kick",
        "Snare",
        "LTom",
        "MTom",
        "HTom",
        "RimShot",
        "Clap",
        "CHihat",
        "OHihat",
        "Crash",
        "Ride",
        "Shaker",
        "Perc1",
        "Perc2"
    }

    local how_many = #names

    -- Criar as tracks.
    local tl = Session:new_midi_track(
        ARDOUR.ChanCount(ARDOUR.DataType ("midi"), 1),
        ARDOUR.ChanCount(ARDOUR.DataType ("midi"), 1),
        true,
        ARDOUR.PluginInfo(), nil,
        ARDOUR.RouteGroup(),
        how_many,
        "Drum Track",
        ARDOUR.PresentationInfo.max_order,
        ARDOUR.TrackMode.Normal,
        true
    )

    -- Renomear as tracks.
    local i = 1
    for track in tl:iter () do
        track:set_name (names[i])
        i = i + 1
    end

end end

function icon (params)
return function (ctx, width, height)
-- 1. Fundo da Drum Machine
ctx:set_source_rgb (0.15, 0.15, 0.15)
ctx:rectangle (0, 0, width, height)
ctx:fill ()

-- 2. Configurações da Grade
local pad_size = width * 0.125 -- 2 pixels
local color_active = {0.9, 0.9, 0.9}
local color_inactive = {0.35, 0.35, 0.35}

-- 3. Desenho da Grade
for row = 0, 2 do
    for col = 0, 3 do
        local is_active = false

        if (row == 0 and (col == 0 or col == 2)) then
            is_active = true -- Bumbo
            elseif (row == 1 and (col == 1 or col == 3)) then
                is_active = true -- Caixa
                elseif (row == 2) then
                    is_active = true -- Chimbal
                    end

                    if is_active then
                        ctx:set_source_rgb (color_active[1], color_active[2], color_active[3])
                        else
                            ctx:set_source_rgb (color_inactive[1], color_inactive[2], color_inactive[3])
                            end

                            local px = width * 0.0625 + (col * width * 0.25)

                            local py = height * 0.1875 + (row * height * 0.25)

                            ctx:rectangle (px, py, pad_size, pad_size)
                            ctx:fill ()
                            end
                            end
                            end
                            end
