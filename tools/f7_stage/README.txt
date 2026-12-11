LDGF internal F7 Post-Scene x86 producer, independent of DangoMusic.

The observer hooks the instruction AFTER the fixed Source client.dll
PostViewDrawScene virtual call. It does not patch/replace the shared
view-render vtable target used by other plugins. The exact client.dll
SHA-256 and 13 callsite bytes must match; MinHook must disassemble and
relocate the following instructions or the plugin refuses.
This is an experimental compatibility strategy, not proven coexistence.

It samples the existing game D3D9 RT0 and Depth on the render-thread
callback, checks viewport origin, depth range, surface dimensions/MSAA
and COM identity, and sends bounded by-value Type 8 metadata to LDB Host.
It never executes a GPU copy, changes render state or retains surfaces.
At most 24 submissions, spaced >=45 qualifying callbacks apart.

Install: copy bin/neko/plugins/LDGFF7Stage.dll alongside regular
plugins, using a research-only -insecure offline game installation.
Existing DangoMusic binary/config are NOT replaced. Host is the existing
F7 read-only PhaseSurface binary plus hostplugin.ini.
On failure inspect bin/neko/plugins/LDGFF7Stage.log.
On success inspect HostPlugins/LDGFHost.log.
Never hot-unload this pinned hook; restart game to remove.
