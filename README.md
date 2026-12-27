# Precis Driver Suite 1.4.0

Identifies the exact make and model of a Windows PC and installs the right drivers from Windows Update.

## Install
Run **PrecisSetup.exe** (installs to `C:\Program Files\Precis Driver Suite`, adds Start menu and desktop
shortcuts, registers in Settings > Apps, optional start with Windows).
Silent install: `PrecisSetup.exe /S [/STARTUP] [/D=C:\Path]` · Uninstall: Settings > Apps, or `Precis.exe -uninstall`.

`Precis.exe` can also run on its own without installing (portable use).

## New in 1.4.0
- **Installer** (PrecisSetup.exe) with update support, shortcuts and an "Apps & features" entry.
- **Start with Windows**: a sign-in task that runs with highest privileges (no UAC prompt), optionally minimized
  next to the clock. Closing the window keeps Precis in the notification area; right-click the icon for
  Open / Scan & update all / Exit.
- **Scheduled scan**: daily or weekly at a chosen time; "scan and install automatically" or "scan only".
  Runs in the background as SYSTEM, also when the app is closed; a missed run starts when the PC is turned on.
  Backup and restore point follow the settings on the driver-updates screen. The result is shown in the app
  and as a notification.

## Command line
```
Precis.exe -Auto [-NoBackup] [-NoRestorePoint] [-Silent]
Precis.exe -Scan [-Report]      Precis.exe -Health      Precis.exe -ExportPack E:\
Precis.exe -Startup on|off      Precis.exe -Tray        Precis.exe -Uninstall [-Silent]
```

## Build
Zig (`pip install ziglang`) + `llvm-rc`/`llvm-cvtres`: build `src/main.cpp` to `Precis.exe`, copy it into `setup/`,
then build `setup/setup.cpp` with `Setup.rc` to `PrecisSetup.exe`.

Support: https://paypal.me/Omerq1770 · License: MIT
