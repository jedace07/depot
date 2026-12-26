// SPDX-License-Identifier: MPL-2.0

#pragma once

#include "package.h"

/// Everything the flatpak CLI reports about the installations on this computer
struct FlatpakState {
    QList<Installation> installations;
    QList<Package> packages;
    QList<Remote> remotes;
    /// Why nothing could be loaded, or empty
    QString error;

    /// Runs the flatpak CLI, blocking the calling thread; meant for a worker thread
    static FlatpakState load();
};
