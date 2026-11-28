local utils = require 'mp.utils'

mp.register_event("file-loaded", function()
    local path = mp.get_property("path")
    local time = mp.get_property("time-pos")
    local playlist_file = utils.join_path(os.getenv("HOME"), ".config/mpv/last_playlist")
    local state_file = utils.join_path(os.getenv("HOME"), ".config/mpv/last_state")

    local playlist = ""
    local f = io.open(playlist_file, "r")
    if f then
        playlist = f:read("*l") or ""
        f:close()
    else
        print("[save_state] ⚠ Soubor last_playlist nenalezen.")
    end

    if path and time and playlist ~= "" then
        local out = io.open(state_file, "w")
        if out then
            out:write(playlist .. "|" .. path .. "|" .. time .. "\n")
            out:close()
            print("[save_state] ✅ Stav uložen:", playlist, path, time)
        else
            print("[save_state] ❌ Nelze zapsat do:", state_file)
        end
    else
        print("[save_state] ⚠ Chybějící data:", playlist, path, time)
    end
end)
