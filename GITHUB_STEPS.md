# Getting the Windows .vst3 (about 10 minutes, no programming)
1. Create a free account at github.com (if you don't have one).
2. Click "+" (top right) -> New repository. Name it e.g. leather-sound-module. Private is fine. Create it.
3. On the new repository page click "uploading an existing file". Drag in EVERYTHING from this vst folder:
   the folders .github, plugin, src, tests, tools and the files CMakeLists.txt, ALM_plugin_spec.json, .gitignore.
   (.github is a hidden folder: if your file manager hides it, turn on "show hidden files" first. It must be uploaded, it holds the build recipe.)
   Click "Commit changes".
4. Open the "Actions" tab. A run "Build Windows VST3" starts by itself (first run: 10 to 20 minutes, it downloads JUCE).
5. When it shows a green tick, open the run and download "LeatherSoundModule-VST3-Windows" at the bottom (Artifacts).
6. Unzip it. Right-click install.bat -> Run as administrator.
7. Reaper: Options > Preferences > Plug-ins > VST > Re-scan. Add FX "Leather Sound Module" to a track.
If the run shows a red cross, open it and send me the text of the failed step.
