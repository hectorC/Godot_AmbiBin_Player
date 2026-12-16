@tool
class_name AmbisonicPlayer
extends Node
## Plays 48 kHz ambiX WAVs (orders 1–5) in 16/24-bit PCM or 32-bit float.

signal finished
signal playback_error(message: String)

const RADIUS_PREVIEW_COLORS := [Color("#a6f275"), Color("#ffac56")]
const RADIUS_PREVIEW_SEGMENTS := 64
const MIN_REFERENCE_RADIUS := 0.01

@export_file("*.wav") var audio_file: String
@export var listener: Camera3D
@export var autoplay := false
@export var loop := false:
	set(value):
		loop = value
		if is_instance_valid(_stream):
			_stream.set_loop(value)
@export_range(-60, 12, 0.1, "suffix:dB") var gain_db := 0.0:
	set(value):
		gain_db = value
		if is_instance_valid(_player):
			_player.volume_db = value

@export_group("SAF Decoding")
## Auto uses the WAV's detected order. A lower order drops the higher bands.
@export_enum("Auto", "1st", "2nd", "3rd", "4th", "5th") var decoding_order := 0
@export_enum("Least Squares (LS)", "LS with Diffuse EQ", "Spatial Resampling (SPR)",
	"Time Alignment (TA)", "Magnitude Least Squares (MagLS)") var decoding_method := 4
@export var max_re_weights := true
@export var diffuse_covariance_constraint := false
## SAF applies truncation EQ with LS and with phase simplification disabled.
@export var truncation_eq := true
@export_enum("Off", "Diffuse-field EQ", "Phase Simplification", "Diffuse-field EQ + Phase Simplification")
var hrir_preprocessing := 1
## Leave empty for the bundled KEMAR HRIRs. Assign an imported SOFA resource to use custom HRIRs.
@export var sofa_hrir: SofaHrir

@export_group("Radial Distance Attenuation")
## Fade to silence between the radii and apply any enabled distance filters.
@export var radius_attenuation_enabled := false
## World position of the recording centre. Assign an anchor to enable Move-style translation.
@export var scene_anchor: Node3D
## Use distance-based air absorption during the fade.
@export var physical_distance_attenuation := false
## Reference sphere for Move-style perspective and start of the distance fade.
@export_range(0.01, 100.0, 0.01, "or_greater") var attenuation_inner_radius := 5.0
## Distance from Scene Anchor at which the soundfield reaches silence.
@export_range(0.0, 100.0, 0.01, "or_greater") var attenuation_outer_radius := 15.0
## Reduce treble through the fade when physical air absorption is off.
@export var high_frequency_rolloff_enabled := false
## Show the reference sphere and the outer edge of the fade.
@export var show_attenuation_radii := false:
	set(value):
		show_attenuation_radii = value
		_update_preview_processing()

@export_subgroup("Physical Model")
## Number of metres represented by one Godot unit.
@export_range(0.001, 1000.0, 0.001) var metres_per_unit := 1.0
@export_range(-20.0, 50.0, 0.1, "suffix:°C") var air_temperature_c := 20.0
@export_range(10.0, 100.0, 0.1, "suffix:%") var air_relative_humidity := 50.0
@export_range(70.0, 110.0, 0.001, "suffix:kPa") var air_pressure_kpa := 101.325

var playback_position: float:
	get:
		return _player.get_playback_position() if is_instance_valid(_player) else 0.0

## Detected order, or 0 until the assigned file has been loaded.
var ambisonic_order: int:
	get:
		return _stream.get_ambisonic_order() if is_instance_valid(_stream) and _loaded_path == audio_file else 0

var last_error := ""
var _player: AudioStreamPlayer
var _stream: AmbisonicStream
var _loaded_path := ""
var _last_basis := Basis.IDENTITY
var _radius_preview: MeshInstance3D
var _preview_radii := -Vector2.ONE


func _ready() -> void:
	set_process(show_attenuation_radii)
	if Engine.is_editor_hint():
		return
	_stream = AmbisonicStream.new()
	_stream.set_loop(loop)
	_player = AudioStreamPlayer.new()
	_player.stream = _stream
	_player.volume_db = gain_db
	_player.finished.connect(func(): finished.emit())
	add_child(_player)
	if autoplay:
		play()


func play() -> bool:
	if Engine.is_editor_hint():
		return false
	if not is_node_ready():
		return _fail("Wait for AmbisonicPlayer.ready before calling play().")
	if audio_file.is_empty():
		return _fail("Assign an ambiX WAV (orders 1–5) to Audio File.")
	if _loaded_path != audio_file:
		stop()
		var error := _stream.load_file(audio_file)
		if not error.is_empty():
			return _fail(error)
		_loaded_path = audio_file
	if is_playing():
		return true

	var hrir_bytes := PackedByteArray()
	if sofa_hrir != null:
		hrir_bytes = sofa_hrir.data
		if hrir_bytes.is_empty():
			return _fail("The assigned SOFA HRIR resource is empty.")
	var decoder_error := _stream.configure_decoder(decoding_order, decoding_method, max_re_weights,
		diffuse_covariance_constraint, truncation_eq, hrir_preprocessing, hrir_bytes)
	if not decoder_error.is_empty():
		return _fail(decoder_error)
	_update_listener()
	_player.play()
	if not _player.is_playing():
		return _fail("Could not start the Ambisonic stream.")
	last_error = ""
	set_process(true)
	return true


func stop() -> void:
	if is_instance_valid(_player):
		_player.stop()
	set_process(show_attenuation_radii)


func restart() -> bool:
	stop()
	return play()


func is_playing() -> bool:
	return is_instance_valid(_player) and _player.is_playing()


func _process(_delta: float) -> void:
	if show_attenuation_radii:
		_update_radius_preview()
	if is_playing():
		_update_listener()
	elif not show_attenuation_radii:
		set_process(false)


func _update_preview_processing() -> void:
	if not is_node_ready():
		return
	if not show_attenuation_radii and is_instance_valid(_radius_preview):
		_radius_preview.hide()
	set_process(show_attenuation_radii or is_playing())


func _update_radius_preview() -> void:
	if not is_instance_valid(scene_anchor) or not scene_anchor.is_inside_tree():
		if is_instance_valid(_radius_preview):
			_radius_preview.hide()
		return

	var radii := _attenuation_radii()
	if not is_instance_valid(_radius_preview):
		_radius_preview = MeshInstance3D.new()
		_radius_preview.name = "RadiusPreview"
		_radius_preview.top_level = true
		_radius_preview.cast_shadow = GeometryInstance3D.SHADOW_CASTING_SETTING_OFF
		var material := StandardMaterial3D.new()
		material.shading_mode = BaseMaterial3D.SHADING_MODE_UNSHADED
		material.vertex_color_use_as_albedo = true
		material.vertex_color_is_srgb = true
		_radius_preview.material_override = material
		add_child(_radius_preview, false, Node.INTERNAL_MODE_BACK)
		_preview_radii = -Vector2.ONE

	if radii != _preview_radii:
		var mesh := ImmediateMesh.new()
		mesh.surface_begin(Mesh.PRIMITIVE_LINES)
		for i in range(RADIUS_PREVIEW_COLORS.size()):
			_draw_radius_sphere(mesh, radii[i], i)
		mesh.surface_end()
		_radius_preview.mesh = mesh
		_preview_radii = radii
	_radius_preview.global_position = scene_anchor.global_position
	_radius_preview.show()


func _draw_radius_sphere(mesh: ImmediateMesh, radius: float, index: int) -> void:
	# Tilt the rings differently so two equal radii remain distinguishable.
	var tilt := Basis(Vector3.ONE.normalized(), index * PI / 12.0)
	mesh.surface_set_color(RADIUS_PREVIEW_COLORS[index])
	for axis in [Vector3.RIGHT, Vector3.UP, Vector3.BACK]:
		var start: Vector3 = Vector3.UP if axis == Vector3.RIGHT else Vector3.RIGHT
		for segment in range(RADIUS_PREVIEW_SEGMENTS):
			var angle := TAU * segment / RADIUS_PREVIEW_SEGMENTS
			var next_angle := TAU * (segment + 1) / RADIUS_PREVIEW_SEGMENTS
			mesh.surface_add_vertex(tilt * start.rotated(axis, angle) * radius)
			mesh.surface_add_vertex(tilt * start.rotated(axis, next_angle) * radius)


func _update_listener() -> void:
	var camera := listener if is_instance_valid(listener) else get_viewport().get_camera_3d()
	_update_distance_effects(camera)
	var basis := Basis.IDENTITY
	if camera != null:
		basis = camera.global_transform.basis
		if not basis.is_finite() or is_zero_approx(basis.determinant()):
			return
		if basis == _last_basis:
			return
		basis = basis.orthonormalized()
	if basis != _last_basis and _stream.set_listener_basis(basis):
		_last_basis = basis


func _update_distance_effects(camera: Camera3D) -> void:
	var radii := _attenuation_radii()
	var fade := 1.0
	var air_path_metres := 0.0
	var toward_anchor := Vector3.ZERO
	if is_instance_valid(scene_anchor) and scene_anchor.is_inside_tree() \
			and camera != null and camera.is_inside_tree():
		var offset := scene_anchor.global_position - camera.global_position
		var distance := offset.length()
		if is_finite(distance):
			toward_anchor = offset
			if radius_attenuation_enabled:
				fade = 1.0 - _radius_blend(distance, radii.x, radii.y)
				if physical_distance_attenuation and fade > 0.0:
					var metres := clampf(metres_per_unit, 0.001, 1000.0) if is_finite(metres_per_unit) else 1.0
					air_path_metres = maxf(distance - radii.x, 0.0) * metres

	_stream.set_perspective_translation(toward_anchor, radii.x, fade)
	var rolloff := 0.0
	if not physical_distance_attenuation and high_frequency_rolloff_enabled and fade > 0.0:
		rolloff = 1.0 - fade
	_stream.set_distance_rolloff(rolloff)
	_stream.set_air_absorption(air_path_metres, air_temperature_c, air_relative_humidity, air_pressure_kpa)


func _attenuation_radii() -> Vector2:
	var inner := MIN_REFERENCE_RADIUS
	if is_finite(attenuation_inner_radius):
		inner = maxf(inner, attenuation_inner_radius)
	var outer := maxf(attenuation_outer_radius, inner) if is_finite(attenuation_outer_radius) else inner
	return Vector2(inner, outer)


func _radius_blend(distance: float, inner_radius: float, outer_radius: float) -> float:
	if distance >= outer_radius:
		return 1.0
	if distance <= inner_radius:
		return 0.0
	return smoothstep(0.0, 1.0, (distance - inner_radius) / (outer_radius - inner_radius))


func _fail(message: String) -> bool:
	last_error = message
	playback_error.emit(message)
	return false
