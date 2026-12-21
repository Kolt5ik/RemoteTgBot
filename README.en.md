<p align="center">
  <img src="docs/cover.svg" width="100%" alt="RemoteTgBot — example PC status in Telegram">
</p>

<p align="center">
  <strong>Check your Windows PC from Telegram.</strong><br>
  View CPU load, memory usage and NVIDIA GPU temperature from your phone.
</p>

<p align="center">
  <a href="../../releases/latest/download/RemoteTgBot-Windows-x64.zip"><img src="https://img.shields.io/badge/↓%20Download%20for%20Windows-ZIP-12395a?style=for-the-badge&amp;labelColor=1876ac" alt="Download for Windows x64 — ZIP"></a>
</p>

<p align="center">
  <a href="#quick-start">Quick start</a> ·
  <a href="#features">Features</a> ·
  <a href="#privacy-and-removal">Privacy and removal</a> ·
  <a href="README.md">Русский</a>
</p>

**RemoteTgBot** runs in the Windows 10/11 x64 system tray. It polls the Telegram Bot API, so you can use it without hosting a server or opening inbound ports. The interface is in Russian.

> Your PC must be awake, online and signed in. An old status message shows when the PC last replied. Send `/status` for a fresh reading.

## Quick start

1. Download `RemoteTgBot-Windows-x64.zip` from **Releases** and extract it to a permanent folder.
2. Open [@BotFather](https://t.me/BotFather) and send `/newbot`. Use a separate bot for each PC.
3. Run `Setup.cmd` on your PC. Paste the token into the masked console prompt and press Enter. Never send the token in chat.
4. Within five minutes, send the entire `/start …` command shown on the PC to your new bot in a private chat. Press Esc if a console text selection has paused setup.
5. Check the requesting ID. Only if you initiated the request, type `YES` on the PC and press Enter. Choose `Y` to start at sign-in or `N` for manual startup.
6. Check the paired account with `/access`. Use `/start` to open the menu.

## Features

| Action | Result |
| --- | --- |
| `/status` | CPU load, used and total RAM, and temperature of the first NVIDIA GPU if NVML is available. |
| Screenshot | Sends one image of the primary display after you type `YES` on the PC within 25 seconds. Close the prompt to cancel. |
| Desktop | Opens [Chrome Remote Desktop](https://remotedesktop.google.com/access/), which requires separate setup. |
| Settings | Show or hide optional integrations. |
| Shutdown | Requires a second tap in Telegram within 30 seconds. Save your work first. |

<details>
<summary><strong>Optional integrations</strong></summary>

- **Rolimon’s:** send a Roblox username within two minutes to see public Value and RAP.
- **Claude Code:** requires a client supporting `get_usage` at `%USERPROFILE%\.local\bin\claude.exe`. `ConnectClaude.cmd` can change the account signed in to Claude Code.
- **ChatGPT · Codex:** view Codex limits and credit balance when available. Install the CLI with npm in CMD:

```bat
npm.cmd install --prefix "%LOCALAPPDATA%\RemoteTgBot" --ignore-scripts --no-fund --no-audit --no-save @openai/codex@0.179.0-win32-x64
```

Tap **ChatGPT** and request a device code. Only enter a code you requested for your own PC at `https://auth.openai.com/codex/device`. Approval signs that PC into Codex. Do not share the code.

</details>

## Privacy and removal

The bot checks both sender ID and private chat ID. Windows Credential Manager stores the token and owner ID under `RemoteTgBot`. Preferences and the optional Roblox player ID are in `HKCU\Software\RemoteTgBot`. Revoke a compromised token through @BotFather.

Telegram receives messages, device codes and approved screenshots. Close private windows before approving a screenshot. Optional features use local Codex and Claude Code sessions and public Roblox and Rolimon’s APIs.

Stop the app from the tray icon. Run `Monitor.exe` to start again. To uninstall, stop the app, run `Remove.cmd`, then delete the folder. This removes the pairing, preferences and startup shortcut. Telegram history and separate service sessions remain.

## Build from source

Install Visual Studio Build Tools with **Desktop development with C++** and the Windows SDK. Run `Build.cmd` to build `Monitor.exe` and run the local checks. Repeat checks with `Monitor.exe --test`. No token is required for tests.
