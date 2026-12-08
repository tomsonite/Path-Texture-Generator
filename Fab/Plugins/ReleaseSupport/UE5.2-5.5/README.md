# Material assets for UE 5.2–5.5

Copy this directory's Content folder over the plugin's Content folder in a build staging copy for UE 5.2, 5.3, 5.4, or 5.5. This copies the same material graph and texture assets saved in UE 5.2. The main plugin contains assets saved in UE 5.6 for that release and later.

Set EngineVersion in the staged descriptor to match the target engine, then run that engine's BuildPlugin command. Validate the plugin in a clean test project before packaging the source ZIP. The source ZIP includes the Config, Content, Docs, Resources, and Source folders and the .uplugin descriptor.
