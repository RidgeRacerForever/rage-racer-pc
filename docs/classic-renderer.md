# Rage Racer Classic separation

Classic is an independent project in the local `classic/` directory, with its
own Git history, builds and runtime. It is not linked into the main application.

The main application now uses Modern exclusively. The renderer selector, F10
toggle, Classic polygon presenter and Classic motion interpolation have been
removed. Old renderer preferences migrate to Modern and missing native assets
remain a startup error.

The bitmap HUD, original menu artwork and FMV presentation still use a
compatibility adapter in the main application. Menu previews also retain a
legacy geometry bridge. Removing these adapters is separate work; their
presence does not provide a selectable Classic renderer.
