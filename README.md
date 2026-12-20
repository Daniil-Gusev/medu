# medu

A small cross-platform disk usage analyzer written in C++20 with wxWidgets and SQLite.

[Русская версия](README.ru.md)

Scan a drive or folder to see what takes up space. Folder contents are loaded as you expand them, so large disks can be browsed without loading the whole tree at once.

## Features

- Drive list and folder picker
- Folder tree and file list with logical and on-disk sizes
- Scan progress with the current path, and cancellation
- Reveal the selected item in Finder / Explorer / file manager
- Move to Trash, or delete permanently with confirmation
- Optional administrator scan and on-demand privilege elevation
- Refresh results

## Accessibility

The interface uses native wxWidgets controls on every platform; no generic components are used. Screen reader and keyboard accessibility therefore follow the platform's native behavior.

## Build

Requires a C++20 compiler, Meson, Ninja, wxWidgets 3.2 or newer, and SQLite (bundled by default).

```sh
meson setup build
meson compile -C build
meson compile -C build package
```
