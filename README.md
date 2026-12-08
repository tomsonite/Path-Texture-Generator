# Path Texture Generator

![A white spline projected onto a navy grid as a cyan path texture](Fab/Media/Splash%20Page/00-fab-thumbnail.jpg)

Path Texture Generator is a free Unreal Engine editor plugin that turns open or closed splines into texture assets and previews them on a mesh. It was built in C++ with a dockable Slate tool window. The plugin supports Unreal Engine 5.2–5.8 on 64-bit Windows. This repository’s showcase project uses **Unreal Engine 5.6**.

## Open the showcase

1. Install **Unreal Engine 5.6** and **Visual Studio 2022** with the **Game development with C++** workload and a Windows SDK. [Epic’s Visual Studio setup guide](https://dev.epicgames.com/documentation/en-us/unreal-engine/setting-up-visual-studio-development-environment-for-cplusplus-projects-in-unreal-engine?application_version=5.6)
2. Clone or download this repository and open [Path Texture Generator.uproject](Path%20Texture%20Generator.uproject). If Unreal prompts you to rebuild missing modules, choose **Yes**.
3. The **FabShowcase** level opens with three example paths. Open **Tools → Path Texture Generator** to create or edit a path.

### Build the plugin from PowerShell

If the editor cannot rebuild on launch, close it and run these commands from the repository root. Set `$engine` to your UE 5.6 installation folder, then reopen the project after the build succeeds.

```powershell
$engine = 'C:\Program Files\Epic Games\UE_5.6'
$project = (Resolve-Path 'Path Texture Generator.uproject').Path
$plugin = (Resolve-Path 'Plugins\PathTextureGenerator\PathTextureGenerator.uplugin').Path
& "$engine\Engine\Build\BatchFiles\Build.bat" UnrealEditor Win64 Development "-Project=$project" "-plugin=$plugin" -NoUBTMakefiles -WaitMutex -NoHotReload
```

## Generate a path

Select a spline and preview plane in the viewport, or add them from the tool. Set the path width, edge feathering, and texture resolution, then choose **Generate Path Texture**. The tool renders a mask, saves it as an Unreal texture asset, and applies it to the active plane. Each plane stores its own color, glow, and opacity in a material instance. You can mark a spline or plane to keep it active while selecting other actors.

- [Step-by-step walkthrough](Docs/Walkthrough)
- [Tool window and rendered preview](Fab/Media/Splash%20Page/01-tool-layout.png)
- [Changelog](CHANGELOG.md)
- [License](LICENSE)
