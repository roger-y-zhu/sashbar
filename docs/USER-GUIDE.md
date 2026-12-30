# User guide

## Install

1. Download `sashbar-<version>.zip` from the [releases page](https://github.com/roger-y-zhu/sashbar/releases).
2. Extract it to a folder you will keep, such as `%LOCALAPPDATA%\Programs\Sashbar`. Use a folder on this PC that only you can change, because Sashbar can run from it when you sign in.
3. Run `sashbar.exe` and choose your settings. Each change applies straight away. A typed width applies when you press Enter or move to another setting.

To open the settings again, select the Sashbar icon near the clock, which may be among the hidden icons, or run `sashbar.exe` again. Nothing is added to the Start menu.

The settings window follows Windows light and dark mode, high contrast and the Windows text size.

Sashbar is not signed, so Windows may show a "Windows protected your PC" warning. Only continue if you downloaded it from this repository.

If you move the folder, clear **Start when I sign in** and tick it again, because it remembers where `sashbar.exe` was.

## Upgrade

**From a version you extracted:** clear **Start when I sign in**, so the old version does not start again. Right-click the tray icon and choose **Exit**, then sign out and back in, because Windows Explorer keeps `sashbar-hook.dll` in use. Extract the new zip over the old folder, run `sashbar.exe` and tick the box again if you used it.

**From 0.1.0, which has an installer:** uninstall it before you run the new version.

1. Open the Sashbar settings and write down the taskbar position and the choices for combining buttons and showing windows. Uninstalling puts those Windows settings back to what they were. Widths and the positions of your other taskbars are kept.
2. Uninstall Sashbar in **Settings > Apps > Installed apps**.
3. Sign out and back in.
4. Follow [Install](#install), choose the settings you wrote down, and tick **Start when I sign in** if you used it.

## Mouse shortcuts

Select **All displays** in the settings window and use the Mouse group. Every shortcut is off until you turn it on, and each change applies straight away. **Reset to default** turns them all off.

Middle-click to close closes exactly that window on a button that is not combined. On a combined button with one window it opens the button's menu and chooses "Close window", so you may see the menu flash. If Sashbar cannot find that choice, or the button under the pointer has changed, nothing closes. After a close it ignores middle-clicks for a second.

With combined buttons, middle-click to close and cycling only work when Windows is set to English, because Sashbar reads the number of windows from the button's description.

| Shortcut | What it does |
| --- | --- |
| Scroll on the taskbar | Changes the volume |
| Middle-click a button | Closes that window, instead of opening another one. On a combined button it opens the list of windows so you can close one |
| Click a combined button | Goes to the app's next window, like Ctrl + click |
| Scroll over buttons | Switches to the next or previous window. Scrolling elsewhere on the taskbar still changes the volume, if that is on |
| Double-click empty space | Shows the desktop or opens Task Manager |

Like the custom widths, the shortcuts stay off on a taskbar version Sashbar has not been tested with. They have no effect while a window running as administrator is in front.

## See-through, blur and colour

Select a display in the list on the left of the settings window. Under **Look**, move the **See-through** slider. At **Off** the taskbar looks as Windows draws it, and at 100% its background is fully clear. Icons and text stay solid. Tick **Solid when a window is maximised** to get the normal background back while a maximised window is on that display.

**Blur** softens what shows through the taskbar, from Off to 60. It is greyed out while See-through is Off. **Tint colour** sets the colour of the bar. Choose Windows default, **Windows accent colour**, a colour you have picked, or **Choose a colour**. The accent option follows the colour set in Windows Settings under Personalisation, Colours, including when Windows picks it from your background. With no colour picked, the tint is dark or light to match your Windows theme. With See-through Off, or while a maximised window is on that display with **Solid when a window is maximised** ticked, a picked colour gives a solid bar in that colour.

Tick **Adjust tint to a maximised window** to have the bar take the colour along the window's nearest edge, so a grey app gets a grey bar. It is darkened or lightened where needed to keep the icons readable. With no maximised window, the tint you chose returns. Windows that block screen capture keep your own tint. The colour is read from the screen in memory and never saved or sent anywhere.

It works on a taskbar you have changed in no other way, and follows the **Use custom taskbar** box. Sashbar leaves the look alone while high contrast is on or TranslucentTB is running, and notices either one within a few seconds.

Clear taskbars can make text hard to read on a busy or light wallpaper. Lower the strength if so.

## Floating taskbar

On a display's page, under **Look**, tick **Floating** to lift its taskbar off the screen edge and round its corners. **Corner radius** sets how round they are, from 0 (square) to 20; it starts at 8. With **Square when a window is maximised** ticked, as it is by default, the taskbar goes back to its normal shape while a maximised window is on that display. Floating works with a taskbar on any edge. Windows keeps the same space free for the taskbar; only its background is drawn smaller. It follows the **Use custom taskbar** box.

## Taller or shorter taskbar

On a display's page, type a **Height** from 40 to 96 for a top or bottom taskbar, then press Enter. Above 48 the icons grow too, up to 32. Leave the box empty for Windows' own height. It follows the **Use custom taskbar** box.

## Fit the taskbar to its items

On a display's page, under **Look**, tick **Fit to items** to make its taskbar only as long as what is on it. It grows and shrinks as you open and close apps. It works with a taskbar on any edge, with or without **Floating**, and follows Windows' icon alignment. While a window is maximised on that display the taskbar is full length. It follows the **Use custom taskbar** box.

The space beside a fitted taskbar still belongs to the taskbar, so clicking there does not reach the desktop.

## Icons and buttons

On a display's page, use **Alignment** to choose where that taskbar's icons sit: **Left** or **Centre**, or **Top** or **Centre** on a side taskbar. On the main display this is Windows' own taskbar alignment setting. Other displays can also choose **Same as main display**.

Under **Buttons**, tick **Hide Search**, **Hide Task View**, **Hide Widgets** or **Hide Start button** to remove that button from the taskbar on that display. The Windows key still opens Start.

On the main display, the Search, Task View and Widgets boxes are Windows' own settings, so changing one in Sashbar or in Windows changes it in both. Other displays follow the main display until you change their box. A button you had already hidden in an older version stays hidden until you click its box. Windows keeps these settings when you exit Sashbar. If Windows won't accept a change, Sashbar hides the button itself. **Reset to default** clears your choices and puts Windows' settings back.

## Hiding the taskbar

Each display has its own **Auto-hide** list:

- **Off:** the taskbar stays on screen.
- **Always:** it slides away until the pointer reaches its edge.
- **When maximised:** it hides only while a window is maximised on that display. A full-screen game or video doesn't count.

Tick **Hide this taskbar** to remove the taskbar from a display completely. At least one display keeps its taskbar, so the box is greyed on the last one. Hiding the main display's taskbar also hides the tray, including Sashbar's icon; start Sashbar again to open its settings. The Start menu and quick settings then open on the main display as usual.

Both are off by default. The taskbars come back if Sashbar closes.

Start and Search follow Windows' own icon setting, so on a display with a different icon position they may open away from its icons.

## Turn it off or remove it

| To | Do this |
| --- | --- |
| Undo all taskbar changes | Select **Reset to default** in the settings window and confirm. It clears Sashbar's settings on every display, puts your Windows taskbar settings back to how they were before Sashbar, and clears **Start when I sign in**. There is no undo |
| Stop a taskbar hiding | Set **Auto-hide** to **Off** for that display, or clear **Hide this taskbar** |
| Turn off the positions and widths | Clear **Use custom taskbar** |
| Close Sashbar | Right-click its tray icon and choose **Exit and turn off custom changes**. Settings that belong to Windows, such as the main display's combining, icon position and hiding a bottom taskbar, stay as you chose them |
| Remove Sashbar | Follow the steps below |

To remove Sashbar, do not just delete the folder: that leaves your changed Windows settings and the sign-in task behind.

1. Select **Reset to default** in the settings window and confirm. This clears Sashbar's settings, puts your Windows settings back and stops Sashbar starting when you sign in.
2. Right-click the tray icon and choose **Exit**.
3. Sign out and back in, so Windows Explorer lets go of the DLL.
4. Delete the folder. Delete `%LOCALAPPDATA%\Sashbar` too if you do not want to keep your settings.

If the taskbar looks wrong, see [manual recovery](DEVELOPMENT.md#manual-recovery).

## Compatibility

| | |
| --- | --- |
| Tested | Windows 11 version 26H2, x64, builds 26300.10251 and 26300.10253, which share `Taskbar.dll` 10.0.26100.10248. On 26300.10253 the check covered custom widths and positions on two displays at 100% scaling |
| Displays tested | Up to three, at 100% to 200% scaling, including mixed scaling and portrait |
| Not supported | Windows 10 and ARM64 |

Heights, widths, see-through, blur and colour, floating and fitted taskbars, hidden buttons, and separate positions, icons and combining for other displays, need a small DLL that runs inside Windows Explorer and relies on private details of the taskbar. Sashbar therefore uses it only when the taskbar component is exactly one it has been tested with. After a Windows update changes that component, custom heights and widths, separate settings for other displays, hidden buttons and hiding on the sides or top stay off until a new version of Sashbar supports it. The settings that belong to Windows, such as the main display's combining, still work.

### Moving the taskbar

Putting the taskbar anywhere but the bottom also needs Windows to support it. Microsoft began adding this with the [August 2026 preview update, KB5120998](https://support.microsoft.com/en-us/servicing/os/windows-11/2026/08/kb5120998-windows-11-24h2-25h2-update), and releases such features in stages, so two PCs on the same build can differ. If **Settings > Personalisation > Taskbar > Taskbar behaviours** has no **Taskbar position** option, your PC cannot move its taskbar yet. Open **Settings > Windows Update**, install everything offered, restart, then look again. In one test, a single ordinary update added the option without "Get the latest updates as soon as they're available". Because of the staged release, it may not do so on every PC.

Sashbar finds this out by checking whether the main taskbar moved, so it cannot tell until you choose a position for the main display. About five seconds later, if the taskbar has not moved, the settings window says so and turns off the position lists and side widths.

## Clock and tray

Select **All displays** in the settings window. Everything in Clock and Tray is off until you turn it on. **Reset to default** turns it all off again.

- **Compact clock:** smaller text and a shorter date on side taskbars
- **Seconds and weekday:** show them in the taskbar clock
- **Custom date format:** uses the Windows date codes, such as `ddd d MMM` or `yyyy-MM-dd`
- **Tighter tray icons:** less space around notification area icons on top and bottom taskbars

Changes apply straight away. All except seconds, including the mouse shortcuts, follow the "Use custom taskbar" box. Seconds is a Windows setting, so it stays on until you turn it off or select **Reset to default**.

## Known limitations

- Windows itself only hides a taskbar at the bottom. Sashbar's **Auto-hide** setting for each display extends this to the sides and top. That needs a tested taskbar version, Sashbar running and **Use custom taskbar** selected.
- When buttons are always combined, a side taskbar on another display shows only icons, even when it is wide.
- Labels are cut short on narrow taskbars. At a width of 80, "Search" wraps. On a narrow side taskbar the tray icons stack and the date text shrinks. At a width of 48 the network and speaker icons lose a few pixels.
- Identical displays are hard to tell apart in the settings window, which can only add which one is the main display and where each one sits. Two identical displays on the same side look the same.
- Connecting or disconnecting a display while the settings window is open clears a width you are still typing.
- Icon size follows the taskbar height and cannot be set on its own. Margins cannot be changed.
