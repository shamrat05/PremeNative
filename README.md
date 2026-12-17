<div align="center">

<img src="screens/icon.svg" width="64" height="64" alt="">

# Preme Native by CallCraft Studio

[![Preme Native on Windows 11 with a pin confirmation and window gestures](screens/share.png)](https://callcraftstudio.com/preme-native/)

**Preme Native by CallCraft Studio is a free Windows 11 window manager. Park a chat in a corner, keep a PDF on top or scroll between windows on the taskbar. ScreenGuard fades your screen to black when you step away. Pace brings it back automatically after a timed break.**

[Download PremeNative.exe](https://github.com/shamrat05/PremeNative/releases/latest/download/PremeNative.exe)  ·  [Release notes and checksum](https://github.com/shamrat05/PremeNative/releases/latest)  ·  [CallCraft Studio](https://callcraftstudio.com/preme-native/)

Windows 11 x64  ·  Native C++  ·  One executable  ·  Portable or installed

</div>

## Keep a chat close while you work

If a chat covered the form you were filling in, try this the next time you need to check a reply.

1. Hold the left mouse button on **Minimize**. Drag toward the bottom right and release. A small corner of the chat stays visible above the taskbar.
2. Move away, then hover over that corner. The chat slides into view. Move outside the window and it slides back.
3. Press **Ctrl + Alt + 4** to return the chat to its original position. **Ctrl + Alt + 0** brings everything back.

Each corner holds one window. Dropping a second window there returns the first one. You can also drag the title bar all the way to a corner. Hold Shift to skip parking.

| Top left | Top right | Bottom left | Bottom right |
| :---: | :---: | :---: | :---: |
| Ctrl + Alt + 1 | Ctrl + Alt + 2 | Ctrl + Alt + 3 | Ctrl + Alt + 4 |

<table>
<tr><td width="50%"><img src="screens/windows.png" alt="Window parking and title bar gesture settings"></td><td width="50%"><img src="screens/screenguard.png" alt="ScreenGuard delay, fade preview and wake settings"></td></tr>
<tr><td><strong>Windows</strong><br>Choose which gestures you want to use.</td><td><strong>ScreenGuard</strong><br>Try the fade before you set the delay.</td></tr>
</table>

## How do I keep a window on top?

<img src="screens/pin.png" width="230" alt="Always on top on"> <img src="screens/unpin.png" width="230" alt="Always on top off">

Hold still on an empty part of the title bar for about half a second. Some apps draw their own title bars and take closer to a second to recognize the hold. A small label confirms when Windows has applied the change. On a busy window you may see **Pinning…** briefly before **Always on top**. Hold again to unpin. A drag cancels the hold.

**Which version do I have?** Open **About** in Settings. It shows the installed version. **Check for updates** opens the GitHub release page, where you can download the newest PremeNative.exe. Preme never downloads or installs updates by itself.

**Prefer no labels near the pointer?** Turn off **General → Status labels near the pointer**, or **Status labels** in the tray menu. Confirmations such as **ScreenGuard · On**, **Always on top** and Pace changes stay hidden. Errors such as **Pin unavailable** still appear. With labels off, Ctrl + Space no longer takes over the ← and → keys to adjust the idle delay.

Pin a second window and Preme releases the first one. This applies to pins made by Preme in the current session.

**No room on the title bar?** Select the window, then hold the Preme icon in the notification area for half a second. This works even if the app has no title bar or Minimize button. A quick click still opens Settings. Right-click the icon to see which app the Pin or Unpin command will affect.

| When you want to… | Try this |
| --- | --- |
| Place two windows side by side | Drag Maximize left or right. A diagonal drag selects a quarter. |
| Close a window | Middle-click its title bar. Double Escape is optional. |
| Minimize or maximize | Enable both scroll directions, then use a title bar or running app icon. |
| Change volume | Under **Taskbar**, turn on **Scroll to adjust volume**. Scroll over empty taskbar space or the notification area near the clock. Precision wheels accumulate small movements into steps. |
| Find window actions | Right-click Close or the Preme Native tray icon. |

## How do I restore a minimized window from the taskbar?

Turn **Taskbar → Two-finger scrolling** on or off. The switch applies to all three scroll actions in the **Taskbar** tab. Each action also has its own switch.

Hover over the taskbar icon of a minimized window. Scroll up once to restore it at its previous size. Scroll up again to maximize it. Each swipe or short wheel burst moves one step.

| Where the pointer is | Scroll up | Scroll down |
| --- | --- | --- |
| Single running app icon or blank title bar | Minimized → restored → maximized | Maximized → restored → minimized |
| Grouped running apps | Restore and maximize in pairs. Once all are maximized, cycle through them without resizing | Reverse the sequence |
| Empty taskbar space or notification area | Raise volume | Lower volume |

### What if three windows share one icon?

With four minimized windows, scroll up once per step. Preme restores the first two windows individually, then maximizes each in turn. Repeat for windows three and four. Scroll down to undo those steps in reverse. Each step acts on a window, so tabs inside one browser window stay together.

<img src="screens/taskbar.png" width="340" alt="Taskbar settings for two-finger scrolling, volume and network speed">

**Watching a download?** Turn on **Show network speed** under **Taskbar**. The arrows show received and sent megabytes per second across active physical adapters. The meter looks for spare space on the primary taskbar and hides during ScreenGuard. Move your pointer to the bottom edge of a display to reveal its auto-hidden taskbar. Preme checks which taskbar Windows registered on that display and leaves your auto-hide settings alone. Windows needs to show a taskbar on that display for this to work. If a window such as ChatGPT covers the exact monitor rectangle, Preme leaves one pixel at the bottom for Explorer when you reach the edge. This also works behind a smaller pinned window without switching focus. Disable **Reveal taskbar at the bottom edge** to opt out.

**Make the meter fit.** Open **Network speed**. Choose **Left edge** for the first free spot, or **Beside tray** to sit next to the notification icons. If Widgets occupies the left edge, the meter sits just after it. Use − or + for size, drag the marker, or use the arrows for small moves. Preme saves the settings and looks for a nearby gap if an icon is in the way. Speeds below 1 MB/s show extra decimals. For example, 0.0024 MB/s means 2,400 bytes per second.

<img src="screens/meter.png" width="340" alt="Network meter size controls and draggable taskbar position marker">

Windows draws the transitions using your animation preferences. Preme ignores unidentified buttons and never launches a pinned shortcut. An app’s own full-screen mode, such as F11 in a browser, has separate controls.

Inside an app, scrolling stays with the app. The switch leaves mouse wheel controls and ScreenGuard movement wake alone.

No keyboard shortcut is reserved for this switch. Older touchpads that send only mouse wheel events may appear to Windows as a regular mouse.

## Pace · A screen break timer for Windows 11

**Set an end time.** Choose any routine, then enter minutes, seconds or both and press **Start**. Each routine remembers its own timers. Both count from the start of the session, including breaks.

- **Stop after** ends the session. Leave it blank to keep going.
- **Lock Windows after** requests a one-time lock. Leave it blank to skip locking. Set both timers to the same time to stop and lock together.
- Stopping manually cancels pending timers. After restarting Preme, a routine with either timer set waits for you to start it again.

For a 90-second Custom break, leave minutes blank and enter 90 under seconds. Pace displays it as 1 min 30 sec when you start.

You sit down to fix one line. Forty minutes later, you’re still looking at the same screen. **Pace** gives you a moment to look away, then brings your work back without a click. Your apps stay open.

<img src="screens/pace.png" width="580" alt="Pace presets and custom minutes and seconds for each part of a break cycle">

| Routine | Screen time | Black screen | How to use the break |
| --- | --- | --- | --- |
| 20–20–20 | 20 min | 20 sec | Look at something about 20 feet (6 metres) away. |
| Focus | 25 min | 5 min | Take a short walk between writing sessions. |
| Hourly | 55 min | 5 min | Get up and move between stretches of desk work. |
| Custom | Your choice | Your choice | Set minutes and seconds separately, then choose **Start custom**. |

**Start from the keyboard.** With automatic blackout off, press **Ctrl + Space**. Release the keys, then tap **↑** for the next option or **↓** for the previous one. The list wraps around. Pause for three seconds to start the highlighted routine. Press **Ctrl + Space** again to stop, including during a break. Your choice is saved for next time.

<img src="screens/picker.png" width="414" alt="Pace keyboard picker with the 20–20–20 screen break selected">

**Need the screen back early?** Click, tap or press a key. A fresh work interval starts after the screen returns. Choose **Idle** to go back to blacking out only after inactivity. Only one mode runs at a time. Timed breaks use elapsed time, even during calls or presentations.

Studies of the exact 20–20–20 routine have found [some symptom relief with reminders](https://pubmed.ncbi.nlm.nih.gov/35963776/) and [no clear benefit in another experiment](https://pubmed.ncbi.nlm.nih.gov/36473088/). The [UK Health and Safety Executive](https://www.hse.gov.uk/msd/dse/work-routine.htm) recommends short, frequent breaks or changes of activity.

## What does ScreenGuard do?

Hover over the tray icon to check how many corners are occupied, whether gestures are paused and when ScreenGuard will start.

Open **ScreenGuard** and choose **Test screen fades**. The preview returns automatically. In Idle mode, ScreenGuard waits for your chosen idle delay, fades the desktop to black and briefly shows the time and battery level when available. The text shifts slightly before it disappears.

**Screen fades** controls both ScreenGuard and every Pace routine. Choose Quick (0.60 seconds to black, 0.35 seconds back), Smooth (1.80 and 0.85 seconds, the default) or Gentle (3.20 and 1.60 seconds). Adjust either slider to save a Custom pair from 0.10 to 10 seconds per direction. Choose **Preview fades** to try it. Windows reduced motion takes priority.

<img src="screens/fades.png" width="580" alt="Screen fades settings with separate controls for fading to black and returning to the desktop">

Pace starts the break timer once the screen is fully black. The next work interval starts when the desktop has fully returned.

Press **Ctrl + Space** to turn automatic blackout on or off. The switch in Settings shows the same state.

<img src="screens/shield.png" width="230" alt="ScreenGuard on"> <img src="screens/off.png" width="230" alt="ScreenGuard off">

[![ScreenGuard blackout with a clock, remaining battery and a tip for adjusting the delay](screens/blackout.png)](screens/blackout.png)

- The settings switch updates in place. **Ctrl + Space** starts or stops automatic blackout. Use the picker to choose a routine. Adjust the idle delay and fades in Settings.
- While the blackout instructions are visible, press **Enter** to hide them and keep the screen dark. Turn **ScreenGuard → Show wake tips** back on to see them again. If another program has already reserved Enter, the prompt is omitted.
- Click, tap or press a hardware key to return. Turn on **Wake on pointer movement** to wake with a short glide. A resting finger may send no movement. **Ctrl + Alt + 0** also clears the overlay and returns parked windows.
- **Use Win + L for privacy.** ScreenGuard leaves your session unlocked. A wake key can reach the active application. Windows still controls sleep.

### Keep the room dark at night

<img src="screens/night.png" width="320" align="right" alt="Quiet hours and the switch to keep the PC awake on AC and battery">

Open **Quiet hours**. Turn on **Quiet hours** and click the start and end times to change them. Equal times cover the whole day. ScreenGuard must be enabled for automatic blackout.

Quiet hours hide the clock and tips during blackout. To keep a late screen saver behind the black screen, also turn on **Cover ASUS OLED animations**. For example, set Start to 22:00 and End to 11:00. The extra protection starts once the screen is fully black. It ends when you wake ScreenGuard or the scheduled hours end, even during one long blackout.

This option keeps the display and PC awake while active, which uses more battery. It leaves ASUS OLED Care enabled. It can cover normal desktop windows, but a protected system surface or an exclusive display mode may still appear. Preview does not request power. ScreenGuard dismisses taskbar previews, including grouped windows, and hides the pointer during blackout. A popup may briefly appear before Windows moves it behind ScreenGuard. Windows controls the lock screen and security prompts.

On supported ASUS laptops, use **Open MyASUS → Device Settings → ASUS OLED Care** to change **Pixel Refresh** itself. ScreenGuard leaves the ASUS settings alone. [ASUS OLED Care guide](https://www.asus.com/uk/support/faq/1045651/)

<br clear="right">

### Can I leave a download running while the screen is black?

Open **Quiet hours** and turn on **Keep apps running during blackout**. It starts off to save battery. During a manual or idle blackout, Preme asks Windows to keep the computer running. The display can still power down unless the extra quiet-hours protection is active. The request ends when you wake the screen or turn the switch off. The short preview leaves sleep settings alone.

The switch uses more battery. Closing the lid or choosing Sleep still follows your Windows settings. [Modern Standby can limit this request on battery](https://learn.microsoft.com/en-us/windows/win32/api/winbase/nf-winbase-powersetrequest). An app can also pause its own work when covered.

## Get started

<img src="screens/general.png" width="330" align="right" alt="General settings for sign-in startup, slide speed and app rules">

1. Exit legacy Preme and standalone ScreenGuard instances. Disable their old startup entries. Preme Native can update its own running copy.
2. Download the EXE from [Releases](https://github.com/shamrat05/PremeNative/releases). The build is unsigned. Compare its SHA-256 with the release notes before opening it.
3. Choose **Run once** or **Install**. Installation starts the app and checks its tray icon.
4. Click the tray icon, then **General**. Choose **Start Preme at sign-in** and click **Parking animation** to cycle through Quick, Smooth and Gentle. Windows’ reduced motion preference takes priority.

### Update an installed copy

Download the latest EXE to Downloads and choose **Install**. Preme Native backs up the installed copy, returns parked windows, closes the old instance and starts the new one. It verifies the notification icon and message loop. Check the hidden icons menu if the icon is tucked away. If startup fails, setup attempts to restore the previous version.

For unattended updates use `PremeNative.exe --install`. Wait for the installer process itself to exit. Exit code 0 indicates success. If setup fails, check `%LOCALAPPDATA%\PremeNative\diagnostic.log` for the step and error code. One previous 128 KiB log is retained. Logs omit window titles, commands and input.

**After a restart.** Start Preme at sign-in uses a Windows logon task for your account with normal permissions. It works on battery and AC. If Task Scheduler is unavailable, Preme can use the Startup folder. If you already have a Startup folder shortcut, turn the switch off and on once to use the logon task. With network speed enabled, Preme waits for Explorer to make space. An auto-hidden taskbar shows the meter when you bring the bar into view.

For portable use, exit the previous copy and choose **Run once**. To remove the app, turn off sign-in startup before exiting and deleting the EXE.

<br clear="right">

## Make your own shortcuts

Open **General → Edit shortcuts and app rules**. Save the file, then choose **Apply saved rules**. Only enable shortcuts you want to reserve across Windows.

```ini
[Keys]
Ctrl+Shift+F8=pin
Ctrl+Alt+J=open %USERPROFILE%\Documents
F9=Ctrl+Shift+Tab

[Corners]
1=switch
2=peek
3.notepad.exe=Ctrl+S

[Exclude]
notepad.exe=middle,escape
```

Here the top left opens the task switcher. The top right temporarily minimizes the active window until you leave. An occupied corner always shows its parked window first.

<details>
<summary>More actions and local settings</summary>

Use `park 1` through `park 4`, `tile 1` through `tile 8`, `restore`, `pin`, `hide`, `language`, `pause`, `switch`, a key combination or `open` followed by a file or folder path. Tile positions 5 through 8 are left, right, top and bottom. The `[Modifiers]` section accepts mappings such as `RCtrl=RShift`. Exclusions accept `park`, `pin`, `middle`, `tile`, `down`, `up`, `options`, `escape` and `all` for those gestures.

Settings live in `HKCU\Software\PremeNative` and the optional `%APPDATA%\PremeNative.ini`. Some legacy gesture preferences and window class rules are read if present. Global shortcuts remain reserved while paused. The app does not upload typed text or desktop images.

</details>

## Compatibility and recovery

In Windows Terminal, hold an empty area beside the tabs to pin the window. Drag the Minimize button to park the entire window, including its PowerShell tabs. If a custom title bar misses a drag, focus the window and press Ctrl + Alt + 1 through 4. A custom title bar may only have a narrow draggable area. On adjacent monitors, Preme checks for a free edge and returns the window if the corner has no room. Mixed display scaling still needs hardware testing. A frozen app may need to respond before it can move back. Relaunch Preme Native after an unexpected exit to recover surviving windows with saved positions.

### Why does Task Manager behave differently?

Windows can block a title-bar hold on an administrator window. Select Task Manager and hold Preme’s tray icon instead. You can also right-click the icon and choose **Pin** or **Unpin**. If access is denied, Windows asks you to approve that single change. The same executable handles the request and exits. The tray app keeps its normal permissions. Protected windows, other users’ apps and the Windows security desktop are outside its reach. Elevated parking can still be blocked.

### What has been tested?

On Windows 11 x64 build 26300 at 125% scaling, live tests checked pinning and unpinning, parking, revealing on hover, hiding on exit and returning to the original position. Tested windows include OBS Studio, MyASUS, Chrome, Edge, File Explorer, Notepad, Paint, 7-Zip, the Java Control Panel and PowerShell ISE. The checks used simulated pointer input on actual windows. A different app version, skin or permission level can change the result.

This independent implementation does not bundle legacy Preme, AutoHotkey or a separate ScreenGuard process. The old updater, disabled-window mode and original transparency effects are not included.

<details>
<summary>Build and test from source</summary>

Use PowerShell and MSYS2 UCRT64 GCC with binutils. The build creates the icon and version resources locally.

```powershell
pwsh -File ./build.ps1
$run = Start-Process ./PremeNative.exe -ArgumentList --stress -Wait -PassThru
$run.ExitCode
```

Exit code 0 indicates success. Use `--test` for one round or `--soak` for 250. The tests create temporary windows and exercise pinning, slot replacement, positioning and saved origin recovery. They check sustained GDI and USER growth and skip animations. Use `--benchmark` and `--benchmark-parked` for short samples without live gesture hooks.

Run `./test-install.ps1` to test updates and rollback in an isolated folder. Compile the separate test sources with the compiler and library flags from build.ps1. Build test-touchpad.cpp as a console program with `-DUNICODE` in place of `-municode -mwindows`. It checks simulated movement and can exercise a connected precision touchpad’s hybrid report format. Run it in an unlocked session to exercise the interface, repeat the ScreenGuard switch 100 times, verify status dismissal with settings open, check power requests over 100 blackout and wake cycles, save screenshots and briefly fade the display. Name the rules test `preme-rules.exe`. Run test-pace.cpp to check the picker, custom input, timer delivery and cleanup. Run the controls test visibly with both wheel actions and middle close enabled.

For Windows Terminal, open a disposable window with the fixed title `PremeParkingFixture`, then pass its decimal HWND and `--terminal --throws` to the ChatGPT test executable. The optional ChatGPT test takes a restored ChatGPT window’s decimal HWND and `--throws` or `--hold`. Empty all four slots first. These tests move the pointer and send real input. Leave the mouse alone until they finish.

</details>

Built by [CallCraft Studio](https://callcraftstudio.com/). Explore [Anything for Android](https://callcraftstudio.com/anything/) or [discuss a custom software project](https://callcraftstudio.com/contact/).
