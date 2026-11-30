#!/usr/bin/env bash

# Resolve the relative module names in linuxdeploy's loaders.cache and use
# their bundled dependencies rather than mixing them with host libraries.
export LD_LIBRARY_PATH="$APPDIR/usr/lib/gdk-pixbuf-2.0/2.10.0/loaders:$APPDIR/usr/lib${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}"
