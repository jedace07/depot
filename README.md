# Depot

A Flatpak manager for Plasma, built with Kirigami. Inspired by
[Warehouse](https://github.com/flattool/warehouse).

- **Packages:** search, filter and inspect installed apps and runtimes; uninstall, disable updates, pin, or change version
- **Remotes:** add, enable, disable and remove remotes
- **User data:** see what each app's data takes up, and clean up leftovers from uninstalled apps
- **Snapshots:** back up and restore app data, compatible with Warehouse snapshots
- **Install:** search remotes, or install `.flatpak` and `.flatpakref` files

## Building

```sh
flatpak run org.flatpak.Builder --force-clean --repo=flatpak-repo flatpak-build flatpak/io.github.jedace07.Depot.yml
flatpak build-bundle flatpak-repo depot.flatpak io.github.jedace07.Depot
flatpak install ./depot.flatpak
```

For quicker iteration, build in the SDK and run with the app's permissions:

```sh
flatpak run --filesystem=$PWD --command=bash org.kde.Sdk//6.11 -c "cmake -B build -G Ninja && cmake --build build"
flatpak run --filesystem=$PWD --talk-name=org.freedesktop.Flatpak \
    --filesystem=/var/lib/flatpak:ro --filesystem=~/.local/share/flatpak:ro \
    --filesystem=~/.var/app --filesystem=host-etc:ro \
    --command=./build/bin/depot org.kde.Sdk//6.11
```

## License

[MPL-2.0](LICENSE)
