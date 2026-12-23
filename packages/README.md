# SDK recipes

`levilamina-client-sdk.lua` prepares the SDK for Windows x64, LeviLamina Client
26.60.4, and `levilamina-server-sdk.lua` the one Lamium Server is built with,
LeviLamina 26.60.7 for dedicated servers. What they share is in
`levilamina-sdk.lua`. Both the source archive and the official release archive have pinned
SHA-256 checksums. The release DLL is used only to generate an import library;
it is not copied into Lamium's package or installed into a game instance.

The normal upstream package recipe builds the entire runtime from source. With
these tags and MSVC 14.44 headers, that build fails in `ExecuteCommandEvent.cpp`
because the defaulted `MinecraftCommands` destructor deletes an incomplete
`CommandRegistry`. A pre-existing SDK cache can hide this failure.

The local recipe copies the public API and Minecraft headers, overlaying the
client or server headers in the same order as the upstream build. It generates a module
definition from the official DLL's named exports and uses Microsoft's librarian
to create `LeviLamina.lib`. The game still needs the separately installed runtime.

The package's fetch metadata explicitly marks this import library as shared.
Xmake otherwise treats a Windows `.lib` without an accompanying DLL as static,
which produces an incorrect LGPL compatibility warning. License checking remains
enabled. `dumpbin /dependents bin/Lamium/Lamium.dll` shows `LeviLamina.dll` as a
normal dependency and `bedrock_runtime.dll` as a delay-load dependency. The package
checker rejects additional DLLs and linker inputs in the distributable directory.

Dependencies are explicitly listed, with Bedrock runtime data
`v26.60.5-client.11` and `v26.60.6-server.14` matching each release's source build. Package repository
revisions and transitive versions remain in the project's dependency lock.
Review the source headers, runtime exports, dependencies and checksums together
when upgrading the SDK. Never substitute an unrelated local runtime DLL.

This recipe is Lamium's build integration, not an upstream SDK release. Header
licenses remain those of LeviLamina and its dependencies; see the root notices.
