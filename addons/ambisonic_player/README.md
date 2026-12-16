# Godot AmbiBin Player

Copy `addons/ambisonic_player` into a Godot project. This preview build was tested on Godot 4.8 beta 3 on Windows x64 and macOS (Apple Silicon and Intel). In **Project > Project Settings > Addons > Plugins**, enable **Godot AmbiBin Player SOFA Importer** so `AmbisonicPlayer` appears in **Add Child Node**. Add the node, assign an Audio File and a Camera3D listener, then call `play()` or enable Autoplay. The player decodes to binaural stereo for headphones and sends the result through Godot's standard mixer.

Input files must be 48 kHz ambiX WAVs (ACN/SN3D), with 4, 9, 16, 25, or 36 channels. The player accepts 16-bit and 24-bit PCM and 32-bit float. In the Import dock, choose **Keep File (exported as is)** for the WAV and click **Reimport**.

To use custom HRIRs, import a SimpleFreeFieldHRIR `.sofa` file and assign it to **SOFA HRIR** in the player's **SAF Decoding** group. Start or restart playback to apply decoder changes.

Under **Radial Distance Attenuation**, assign a **Scene Anchor** to enable Move-style translation. **Attenuation Inner Radius** is the Move reference sphere. Camera movement changes the apparent directions and applies inverse-distance gain to each virtual point. **Radius Attenuation Enabled** adds a fade between the inner and outer radii and enables the selected distance filters. With the toggle off, the Move transform continues at all distances.

**Physical Distance Attenuation** adds air absorption during the fade. Set **Metres Per Unit** to match the scene scale. **Physical Model** also exposes temperature, humidity and pressure. **High Frequency Rolloff Enabled** supplies a treble fade when physical air absorption is off. The filters leave the soundfield unfiltered inside the inner radius. [ISO 9613-1](https://www.iso.org/standard/17426.html)

Enable **Show Attenuation Radii** to see the green reference sphere and orange silence boundary in the editor and running scene.

[Project source and support](https://github.com/hectorC/Godot_AmbiBin_Player)

See [LICENSE](LICENSE) and [third-party notices](LICENSES.md).
