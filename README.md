# Depot

A Flatpak manager for Plasma, built with Kirigami. Depot covers the same ground as
[Warehouse](https://github.com/flattool/warehouse), as a native Qt/KDE app:

- **Packages:** browse installed apps and runtimes across the user, system and custom
  installations. Search, filter (by kind, installation, remote, runtime, end of life,
  masked or pinned) and sort them. Open the details of any package, with its properties,
  the apps that use a runtime, and its user data.
- **Package actions:** open, uninstall (one or many, optionally trashing user data),
  disable updates (mask), pin runtimes, change version to another commit, copy the
  launch command, and remove unused runtimes.
- **Remotes:** list, add (popular presets, a URL, or a `.flatpakrepo` file), enable,
  disable and remove remotes.
- **User data:** see how much space each app's `~/.var/app` folder uses, find leftovers
  from uninstalled apps, and open or trash them in bulk.
- **Snapshots:** back up and restore app user data as zstd tarballs. The format matches
  Warehouse's, and existing Warehouse snapshots are listed too.
- **Install:** search the remotes of an installation and install several apps at once,
  or install `.flatpak` bundles and `.flatpakref` files.

Long operations run one at a time in a queue, with progress and cancel in the footer.

## How it works

Depot runs as a Flatpak itself. Every Flatpak operation is a `flatpak` CLI call on the
host through `flatpak-spawn --host`, so system operations get the usual polkit prompts.
Exported icons and installation change notifications are read directly from the
installation folders. User data and snapshots are handled inside the sandbox. Trashing runs
on the host with `gio trash` (or KIO's `kioclient` as a fallback), because the Trash portal
rejects folders.

The code is a C++ backend (`src/*.cpp`) with a QML/Kirigami UI (`src/qml`):

| File | Role |
| --- | --- |
| `host.cpp` | Running host commands, trashing, size helpers |
| `flatpakbackend.cpp` | Loads the state of all installations, queues every action |
| `taskqueue.cpp` | Runs queued tasks one at a time, parsing progress |
| `packagemodel.cpp`, `packagefiltermodel.cpp` | Installed packages, with search and filters |
| `remotemodel.cpp`, `userdatamodel.cpp`, `snapshotmodel.cpp`, `searchmodel.cpp` | The other pages' models |

## Building

Depot builds against the KDE 6.11 runtime. With `org.flatpak.Builder` installed:

```sh
flatpak run org.flatpak.Builder --force-clean --repo=flatpak-repo flatpak-build flatpak/io.github.jedace07.Depot.yml
flatpak build-bundle flatpak-repo depot.flatpak io.github.jedace07.Depot
flatpak install ./depot.flatpak
```

For quicker iteration, build with CMake inside the SDK and run the result with the same
permissions the app gets:

```sh
flatpak run --filesystem=$PWD --command=bash org.kde.Sdk//6.11 -c "cmake -B build -G Ninja && cmake --build build"
flatpak run --filesystem=$PWD --talk-name=org.freedesktop.Flatpak \
    --filesystem=/var/lib/flatpak:ro --filesystem=~/.local/share/flatpak:ro \
    --filesystem=~/.var/app --filesystem=host-etc:ro \
    --command=./build/bin/depot org.kde.Sdk//6.11
```

## License

Depot is licensed under the [Mozilla Public License 2.0](LICENSE).
