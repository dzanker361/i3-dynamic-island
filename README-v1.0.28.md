# i3 Dynamic Island 1.0.28 – odkazy jako nový panel prohlížeče

- YouTube, Twitch a mrkaj.me se otevírají jako **nový panel** běžícího
  prohlížeče (Zen/Firefox `--new-tab`, qutebrowser `--target tab`), ne jako
  nové okno.
- Prohlížeč se volí sám: `zen-browser`, `firefox`, `librewolf`, `chromium`…;
  `xdg-open` jen nakonec (bez výchozího prohlížeče potichu nic neudělá).
  Pevně: `[launcher] browser = zen-browser`.
- Video z YouTube: **Enter = nový panel v prohlížeči**, Shift+Enter = přehrát
  v `mpv-history` / `mpv` (dřív obráceně).
- `yt-dlp` se najde i v `~/.local/bin` (pip install --user), i když tam helper
  nemá PATH.

Instalace: `bash install.sh --zkouska && bash install.sh`
