# Cascade sample app (cascade_app): release notes

The version is set once, in `gui/uidef/CMakeLists.txt` (`CASCADE_APP_VERSION`
and `CASCADE_APP_MATURITY` on the `cascade_app` target), and shown by the
engine's rule: 1.0 with maturity alpha reads "alpha 1.a". It is the app's own
version; the engine inside it keeps its own ("beta 1.e").

## alpha 1.a (1.0.0) -- 2026-12-17, first versioned build

Owner 2026-12-17: "we version it starting alpha", and "yes" to the app having
its own version.

- Cascade ERP over its own data copy (`.\cascade_app.run.ps1`, `-Reset` makes a
  fresh copy and moves the old one aside), or through x64base_sqld
  (`-Server host:port/db`).
- Edit cells, Add row, Delete row, Commit edits and Roll back, in both modes.
  An edit is refused when someone changed the value first. Grids re-read on
  their own (no Refresh button).

Where the version shows: the window title ("Cascade Precision Mfg - alpha 1.a")
and the app's console log, with the engine version and commit. In server mode
the log also names the server's version from its greeting.
