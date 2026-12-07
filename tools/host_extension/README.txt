LDGF LDB integration diagnostic — not frame generation.
Requires matching LDB 1.3.6 host-extension Client+Host build with ordered messages, x64 Host, server.plugins=True.
Copy LDBHostExtension.dll into HostPlugins beside L4D2Bridge64.exe.
Install matching Observer 0.2.0 in bin/neko/plugins. Do not install the standalone experimental DXVK x86.
Local/offline only. Send LDGFHost.log (beside Host plugin), LDGF-Studio-Observer.log and LDB session logs.
Host plugin records bounded camera and pose receipt, exact dispatcher UID, Present/Reset lifecycle, and bound depth description. No image copy, generated frames, or stable engine-frame claim. No public release.
