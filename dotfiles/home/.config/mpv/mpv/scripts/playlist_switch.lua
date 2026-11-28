local utils = require 'mp.utils'

-- Konfigurace
local playlist_dir = os.getenv("HOME") .. "/.config/mpv/playlists"
local state_file   = os.getenv("HOME") .. "/.config/mpv/last_playlist"

-- Načíst všechny playlisty
local function get_playlists()
    local res = {}
    local p = io.popen('ls -1 "'..playlist_dir..'"/*.m3u 2>/dev/null')
    if p then
        for line in p:lines() do
            table.insert(res, line)
        end
        p:close()
    end
    table.sort(res)
    return res
end

-- Načíst aktuální playlist
local function get_current()
    local f = io.open(state_file, "r")
    if f then
        local line = f:read("*l")
        f:close()
        return line
    end
    return nil
end

-- Uložit aktuální playlist
local function save_current(path)
    local f = io.open(state_file, "w")
    if f then
        f:write(path)
        f:close()
    end
end

-- Přepnout playlist
local function switch_playlist()
    local playlists = get_playlists()
    if #playlists == 0 then
        mp.osd_message("Žádné playlisty nenalezeny")
        return
    end

    local current = get_current()
    local next_index = 1

    if current then
        for i, p in ipairs(playlists) do
            if p == current then
                next_index = i % #playlists + 1
                break
            end
        end
    end

    local next_playlist = playlists[next_index]
    save_current(next_playlist)

    -- Přepnout playlist
    mp.commandv("loadlist", next_playlist, "replace")
    mp.osd_message("Playlist: " .. utils.basename(next_playlist))
end

-- Klávesa pro přepnutí (P)
mp.add_key_binding("P", "switch_playlist", switch_playlist)

-- Funkce pro script-message přes IPC
mp.register_script_message("switch_playlist", switch_playlist)
