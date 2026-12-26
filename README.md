<picture>
  <source media="(prefers-color-scheme: dark)" srcset="marca/svg/squelch-panel_logo-fundo-escuro.svg">
  <img src="marca/svg/squelch-panel_logo-fundo-claro.svg" alt="Squelch Panel" width="420">
</picture>

**Streams, chat and live info in one panel, inside OBS.**

[Português](README.pt-BR.md)

Squelch Panel is a free, open source plugin for OBS Studio on Windows, made for people who stream alone, with a single monitor, to more than one platform. It adds three docks that look like the rest of OBS.

> **Beta.** It has automated tests and works on the author's PC, but it has not been through a long live stream yet. Try it on a private stream first.

## What it does

**Multistream**
- Sends the same stream to extra destinations (Kick, YouTube or any RTMP/RTMPS server) without encoding twice.
- Each destination has its own audio track, so you can keep music out of YouTube, for example.
- Each destination can start with OBS or by hand.

**Chat**
- Twitch, Kick and YouTube messages in one list, with the platform icon next to each message.
- Transparent chat over the game that ignores the mouse, fades out and does not show up in your stream. Font, size, weight, outline and background are up to you.

**Live info**
- Change title and category on Twitch, Kick and YouTube at once.
- Game search with cover art and how many people are watching on Twitch and Kick, and a check that the game exists on both before you apply.
- On YouTube, also description, privacy and thumbnail. It creates the broadcast if there is none.

## Install

You need Windows 10 or 11 (64-bit) and OBS Studio 33. It was tested with 33.0.3.

1. Download `squelch-panel-<version>-windows-x64.zip` from the [Releases page](https://github.com/Tushirotv/squelch-panel/releases).
2. Close OBS.
3. Extract the zip into `C:\ProgramData\obs-studio\plugins`. Create the folder if it does not exist. You should end up with `C:\ProgramData\obs-studio\plugins\squelch-panel\squelch-panel.dll`.
4. Open OBS and turn on the docks in the **Docks** menu: **Multistream**, **Chat** and **Live info**.

To uninstall, close OBS and delete the `squelch-panel` folder.

## Set up

**Extra destinations.** In the Multistream dock, add the server and the stream key from each platform. The main destination is still the one in the OBS settings. Use an H.264 encoder and turn off Twitch Enhanced Broadcasting.

**Twitch and Kick chat.** Type the channel names. No login needed.

**Title, category and YouTube chat.** These need authorization, in the **Accounts** window (the gear in the Live info dock). On Twitch, click authorize and confirm on the site. On Kick and YouTube, for now, you use your own app: the window shows the steps and opens the right page.

## Privacy

- There is no Squelch Panel server and no usage tracking. The plugin talks directly to the platforms.
- Stream keys, client secrets and authorizations are encrypted by Windows (DPAPI) and only open with your user on your PC.
- During Kick and Google authorization, the plugin listens on port 48150, on your PC only, and closes it afterwards.

## Known limits

- Windows only.
- Kick has no official public chat reading for this use. The plugin reads it the way the site does, so it can stop working if Kick changes something.
- YouTube has a daily API quota. When it runs out, YouTube chat stops until the next day.

## Build

You need Visual Studio 2022 (or Build Tools) with C++ and OBS Studio installed in the default folder.

```powershell
.\preparar.ps1     # downloads the OBS sources, obs-deps and Qt (about 330 MB)
.\compilar.ps1     # builds the plugin
.\testes\rodar.ps1 "$env:TEMP\squelch-panel-tests"   # tests, needs Python
.\instalar.ps1     # copies it to OBS, with OBS closed
.\empacotar.ps1    # creates the release zip in dist
```

The code and its comments are in Portuguese. The interface is in English and Brazilian Portuguese, in `data/locale`.

## License

[GPL-2.0-or-later](LICENSE). The Inter Tight typeface used in the logo is under the [SIL Open Font License](marca/fonte/InterTight-OFL.txt).

Squelch Panel is an independent project, not affiliated with OBS, Twitch, Kick, YouTube or Google. Their names and logos belong to their owners.
