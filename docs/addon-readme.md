# Godot AmbiBin Player

Copy `addons/ambisonic_player` into a Godot project. This preview build was tested on Godot 4.8 beta 3 on Windows x64 and macOS (Apple Silicon and Intel). In **Project > Project Settings > Addons > Plugins**, enable **Godot AmbiBin Player SOFA Importer** so `AmbisonicPlayer` appears in **Add Child Node**. Add the node, assign an Audio File and a Camera3D listener, then call `play()` or enable Autoplay. The player decodes to binaural stereo for headphones and sends the result through Godot's standard mixer.

Input files must be 48 kHz ambiX WAVs (ACN/SN3D), with 4, 9, 16, 25, or 36 channels. The player accepts 16-bit and 24-bit PCM and 32-bit float. In the Import dock, choose **Keep File (exported as is)** for the WAV and click **Reimport**.

To use custom HRIRs, import a SimpleFreeFieldHRIR `.sofa` file and assign it to **SOFA HRIR** in the player's **SAF Decoding** group. Start or restart playback to apply decoder changes.

Assign a `Node3D` to **Soundfield Translation > Scene Anchor** and enable **Translation Enabled**. **Two-Radius Focus** preserves the original field inside the inner radius and narrows it toward the anchor by the outer radius. **Ambix Move** uses **Move Reference Radius** and the camera's position to change each virtual direction and its level. Switch **Translation Mode** in the **Remote** Inspector to compare during playback.

Enable **Show Translation Radii** to see the selected mode's spheres in the editor or running scene. Cyan and violet mark the inner and outer radii in **Two-Radius Focus**. In **Ambix Move**, cyan marks the reference sphere.

Under **Distance Attenuation**, enable **Radius Attenuation Enabled** for a smooth volume fade between **Attenuation Inner Radius** and **Attenuation Outer Radius**. Playback is at **Gain dB** inside and silent at or beyond the outer limit. Each radius pair is measured independently in Godot units.

Enable **High Frequency Rolloff Enabled** to reduce treble within the volume fade. It requires radius attenuation and follows the attenuation radii.

With radius attenuation on, enable **Physical Distance Attenuation** to model spherical spreading and air absorption beyond the inner radius. The inner radius is the unchanged reference, and the fade to silence at the outer radius applies only in the standard mode. Set **Metres Per Unit** to match the scene scale. **Physical Model** also exposes temperature, humidity and pressure for the air absorption filter. A zero inner radius uses a 1 cm reference. [ISO 9613-1](https://www.iso.org/standard/17426.html)

Enable **Show Attenuation Radii** to see the distance boundaries in the editor and running scene. Green marks the inner radius, and orange marks the outer radius in the standard mode. The attenuation and translation previews can be used together.

[Project source and support](https://github.com/hectorC/Godot_AmbiBin_Player)

See [LICENSE](LICENSE) and [third-party notices](LICENSES.md).
