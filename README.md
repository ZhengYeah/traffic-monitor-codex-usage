# Codex Monitor 1.1 for Windows x64

This unofficial TrafficMonitor plugin shows the percentage of ChatGPT Codex quota used in the seven-day window. A display of **7d 62%** means 62% of that quota has been used. Hover for its reset date and time in local time. Usage refreshes once per hour while TrafficMonitor is running, with an initial fetch at startup. The plugin does not calculate token totals, API costs or network traffic.

## Install

1. Use a recent x64 TrafficMonitor with plugin support and the native Windows Codex CLI. Run `codex --version` and `codex login status` in Windows PowerShell. If needed, run `codex login` and sign in with ChatGPT. A WSL-only install or an API key alone will not provide these ChatGPT quotas.
2. Extract the archive. Optionally run `.\SmokeTest.exe` in PowerShell from this directory. It loads the adjacent DLL and uses itself as a mock server. Expect PASS and 7d 62% used. This does not contact OpenAI.
3. Exit TrafficMonitor from its tray menu. Copy only CodexMonitor.dll into the plugins folder beside TrafficMonitor.exe. Create the folder if missing.
4. Restart TrafficMonitor. Right-click its taskbar panel, open Display Settings and enable **Codex 7d usage**. In Chinese, use 显示设置. Check Options > General > Plugin Management (选项 > 常规设置 > 插件管理) if missing.
5. Allow a few seconds for the initial fetch. Only the seven-day window is displayed. If the account does not report one, the item shows **--**.

## Troubleshooting

- Two dashes mean unavailable, expired or waiting for fresh data. Check the tooltip. Run Codex under the same Windows user as TrafficMonitor. Use the normal non-elevated account.
- The plugin searches absolute drive paths in PATH for codex.exe and common global npm layouts. For a custom install, locate the trusted native codex.exe, not a .cmd or .ps1 wrapper. For npm try `Get-ChildItem (npm root -g)\\@openai -Filter codex.exe -Recurse` in PowerShell.
- To pin the executable, replace the example path in this PowerShell command and restart TrafficMonitor after signing out of Windows and back in.

```powershell
[Environment]::SetEnvironmentVariable('CODEX_MONITOR_EXE','C:\Tools\Codex\codex.exe','User')
```

- The binaries are unsigned. To build locally, run `build.cmd` from an x64 Native Tools Command Prompt for Visual Studio 2022 with Desktop development with C++, or with x64 MinGW-w64 `gcc` and `g++` on PATH. This builds and tests in `out`. Use the DLL from `out`.
- To remove the plugin, exit TrafficMonitor, delete its copy of CodexMonitor.dll and restart.

## Operation and verification

Loading the plugin launches a hidden codex.exe app-server on the first monitoring callback, even if its item is hidden. It uses the CLI's existing sign-in, communicates over private standard I/O pipes and asks for account/rateLimits/read immediately after initialization, then once per hour while TrafficMonitor runs. The seven-day window is identified by its reported duration (10,080 minutes), whether it appears as the primary or secondary window. The CLI needs network access. The plugin creates no chat turns, reads no credential files directly and writes no usage logs. A timeout after 30 seconds or a disconnect clears the display and schedules a retry after one hour. A Windows job object closes the child when the host exits.

The source includes tests for quota parsing, seven-day window selection and used-percentage formatting. Monitor tests use a simulated clock and local pipes to check startup requests, hourly refreshes and timeout retries. The bundled smoke test exercises the Windows plugin interface, single-item display, process startup and pipe exchange with synthetic data. These checks do not verify live authenticated results or integration with the TrafficMonitor user interface.

## Sources and notices

- TrafficMonitor interface by Zhong Yang, included under the Anti 996 license. See TrafficMonitor-LICENSE.txt and https://github.com/zhongyang219/TrafficMonitor/blob/master/include/PluginInterface.h
- cJSON 1.7.19 under MIT. See cJSON-LICENSE.txt and https://github.com/DaveGamble/cJSON
- Codex app server documentation at https://developers.openai.com/codex/app-server/
