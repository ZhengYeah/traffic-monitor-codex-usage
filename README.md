# Codex Usage Monitor (TrafficMonitor plugin)

This unofficial [TrafficMonitor](https://github.com/zhongyang219/TrafficMonitor) plugin shows the percentage of ChatGPT Codex quota used in the seven-day window. A display of **7d 62%** means 62% of that quota has been used. Hover for its reset date and time in local time. Usage refreshes every 30 minutes while TrafficMonitor is running, with an initial fetch at startup. The plugin does not calculate token totals, API costs or network traffic.

![Screenshot of the plugin](screenshot.png)

Double-click the Codex usage area to open [ChatGPT](https://chatgpt.com/) in your default browser.

## Install

1. Install the native Windows Codex CLI. Run `codex --version` in Windows PowerShell to verify the installation. If needed, run `codex login` and sign in with ChatGPT. A WSL-only install or an API key alone will not provide these ChatGPT quotas. 
2. Exit TrafficMonitor from its tray menu. Copy only CodexMonitor.dll into the `plugins` folder beside TrafficMonitor.exe. Create the folder if missing.
3. Restart TrafficMonitor. Right-click its taskbar panel, open Display Settings and enable **Codex 7d usage**. 
4. Allow a few seconds for the initial fetch.

## Troubleshooting

- Two dashes mean unavailable, expired or waiting for fresh data. Check the tooltip. Run Codex under the same Windows user as TrafficMonitor. Use the normal non-elevated account.
- The plugin searches absolute drive paths in `PATH` for `codex.exe` and common global npm layouts. For a custom install, add the folder containing the native `codex.exe` to `PATH` and restart TrafficMonitor. For npm try `Get-ChildItem (npm root -g)\@openai -Filter codex.exe -Recurse` in PowerShell.
- The binaries are unsigned. To build locally, run `build.cmd` from an x64 Native Tools Command Prompt for Visual Studio 2022 with Desktop development with C++, or with x64 MinGW-w64 `gcc` and `g++` on PATH. This builds and tests in `out`. Use the DLL from `out`.
- To remove the plugin, exit TrafficMonitor, delete its copy of CodexMonitor.dll and restart.

## Operation and verification

Loading the plugin launches a hidden codex.exe app-server on the first monitoring callback, even if its item is hidden. It uses the CLI's existing sign-in, communicates over private standard I/O pipes and asks for account/rateLimits/read immediately after initialization, then every 30 minutes while TrafficMonitor runs. The seven-day window is identified by its reported duration (10,080 minutes), whether it appears as the primary or secondary window. The CLI needs network access. The plugin creates no chat turns, reads no credential files directly and writes no usage logs.

If the CLI exits, fails to start, or cannot provide a weekly reading, the plugin clears the display and retries after 15 seconds. Requests time out after 30 seconds. Each consecutive failure doubles the retry delay up to 30 minutes. A successful reading resets the delay and resumes the normal 30-minute refresh schedule.

The source includes tests for quota parsing, seven-day window selection and used-percentage formatting. Monitor tests use a simulated clock and local pipes to check startup requests, 30-minute refreshes, timeouts, disconnects and recovery. The bundled smoke test exercises the Windows plugin interface, single-item display, process startup and pipe exchange with synthetic data.

## Sources and notices

- TrafficMonitor interface by Zhong Yang, included under the Anti 996 license. See TrafficMonitor-LICENSE.txt and https://github.com/zhongyang219/TrafficMonitor/blob/master/include/PluginInterface.h
- cJSON 1.7.19 under MIT. See cJSON-LICENSE.txt and https://github.com/DaveGamble/cJSON
- Codex app server documentation at https://developers.openai.com/codex/app-server/
