# Godot AmbiBin Player

Copy `addons/ambisonic_player` into a Godot project. This preview build was tested on Godot 4.8 beta 3 on Windows x64 and macOS (Apple Silicon and Intel). In **Project > Project Settings > Addons > Plugins**, enable **Godot AmbiBin Player SOFA Importer** so `AmbisonicPlayer` appears in **Add Child Node**. Add the node, assign an Audio File and a Camera3D listener, then call `play()` or enable Autoplay. The player decodes to binaural stereo for headphones and sends the result through Godot's standard mixer.

Input files must be 48 kHz ambiX WAVs (ACN/SN3D), with 4, 9, 16, 25, or 36 channels. The player accepts 16-bit and 24-bit PCM and 32-bit float. In the Import dock, choose **Keep File (exported as is)** for the WAV and click **Reimport**.

To use custom HRIRs, import a SimpleFreeFieldHRIR `.sofa` file and assign it to **SOFA HRIR** in the player's **SAF Decoding** group. Start or restart playback to apply decoder changes.

Assign a `Node3D` to **Soundfield Translation > Scene Anchor** to define the centre for both effects. Enable **Translation Enabled**. Inside **Translation Inner Radius**, the soundfield stays unchanged. Between the inner and outer radii, the field narrows toward the anchor. At and beyond **Translation Outer Radius**, the full field is focused toward the anchor.

Enable **Show Translation Radii** to see the two spheres in the editor or running scene. Cyan marks the inner radius, and violet marks the outer radius. Set a nonzero radius to see its outline.

Under **Distance Attenuation**, enable **Radius Attenuation Enabled** for a smooth volume fade between **Attenuation Inner Radius** and **Attenuation Outer Radius**. Playback is at **Gain dB** inside and silent at or beyond the outer limit. Each radius pair is measured independently in Godot units.

Enable **Show Attenuation Radii** to see the distance fade boundaries in the editor and running scene. Green marks the inner radius, and orange marks the outer radius. The attenuation and translation previews can be used together.

[Project source and support](https://github.com/hectorC/Godot_AmbiBin_Player)

See [LICENSE](LICENSE) and [third-party notices](LICENSES.md).
