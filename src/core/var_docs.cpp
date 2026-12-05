#include "var_docs.h"
#include "categories.h"
#include <cstring>

namespace tc_docs
{
	namespace
	{
		struct ExactEntry
		{
			const char* name;
			const char* summary;
			const char* range;
		};

		// Exact documentation for key, high-impact, and non-obvious GTA V timecycle variables.
		constexpr ExactEntry kExactDocs[] = {
			// Sun, Moon & Lighting
			{ "light_dir_mult", "Direct sunlight/moonlight intensity multiplier on world geometry.", "0.0 - 60.0+" },
			{ "light_directional_amb_intensity", "Strength of directional ambient bounce light from the sun/moon.", "0.0 - 5.0" },
			{ "light_directional_amb_intensity_mult", "Global multiplier for directional ambient intensity.", "0.0 - 2.0" },
			{ "light_directional_amb_bounce_enabled", "Enables/blends directional ambient ground bounce (0 = off, 1 = on).", "0.0 - 1.0" },
			{ "light_amb_down_wrap", "Controls how far downward ambient light wraps around curved surfaces.", "0.0 - 1.0" },
			{ "light_natural_amb_down_intensity", "Intensity of downward sky/hemisphere ambient fill light.", "0.0 - 8.0" },
			{ "light_natural_amb_up_intensity", "Intensity of upward ground-reflected natural ambient light.", "0.0 - 5.0" },
			{ "light_natural_amb_up_intensity_mult", "Multiplier for upward natural ambient bounce.", "0.0 - 2.0" },
			{ "light_natural_push", "Adds extra natural ambient lift in shadowed areas.", "0.0 - 1.0" },
			{ "light_ambient_bake_ramp", "Controls blend of baked vertex ambient lighting.", "0.0 - 1.0" },
			{ "light_artificial_int_down_intensity", "Downward artificial ambient intensity inside interiors.", "0.0 - 2.0" },
			{ "light_artificial_int_up_intensity", "Upward artificial ambient intensity inside interiors.", "0.0 - 2.0" },
			{ "light_artificial_ext_down_intensity", "Downward artificial ambient intensity for exterior night lights.", "0.0 - 2.0" },
			{ "light_artificial_ext_up_intensity", "Upward artificial ambient intensity for exterior night lights.", "0.0 - 2.0" },
			{ "ped_light_mult", "Multiplier for extra rim/fill light applied to peds.", "0.0 - 2.0" },
			{ "light_amb_occ_mult", "Global ambient occlusion multiplier on world surfaces.", "0.0 - 2.0" },
			{ "light_amb_occ_mult_ped", "Ambient occlusion multiplier specifically on peds.", "0.0 - 2.0" },
			{ "light_amb_occ_mult_veh", "Ambient occlusion multiplier specifically on vehicles.", "0.0 - 2.0" },
			{ "light_amb_occ_mult_prop", "Ambient occlusion multiplier specifically on props.", "0.0 - 2.0" },
			{ "light_amb_volumes_in_diffuse", "Blends ambient light volumes into diffuse shading.", "0.0 - 1.0" },
			{ "light_ped_rim_mult", "Strength of rim/backlight highlight around characters.", "0.0 - 2.0" },
			{ "light_vehicle_second_spec_override", "Blends secondary specular clear-coat highlight on vehicles.", "0.0 - 1.0" },
			{ "light_vehicle_intenity_scale", "Overall vehicle specular/reflection intensity scale.", "0.0 - 3.0" },
			{ "natural_ambient_multiplier", "Master multiplier for all natural outdoor ambient lighting.", "0.0 - 3.0" },
			{ "artificial_int_ambient_multiplier", "Master multiplier for interior artificial ambient lighting.", "0.0 - 3.0" },
			{ "light_direction_override", "Blends between real sun/moon vector and manual override direction.", "0.0 - 1.0" },
			{ "light_direction_override_overrides_sun", "When 1, override vector replaces the sun direction.", "0.0 or 1.0" },

			// God Rays & Volumetrics
			{ "light_ray_mult", "Intensity of volumetric sun shafts (god rays) above water.", "0.0 - 20.0" },
			{ "light_ray_underwater_mult", "Intensity of volumetric sun shafts visible underwater.", "0.0 - 20.0" },
			{ "light_ray_dist", "Maximum distance from camera where god rays are rendered.", "10.0 - 150.0 m" },
			{ "light_ray_heightfalloff", "Rate at which god rays fade with altitude.", "0.0 - 5.0" },
			{ "light_ray_height_falloff_start", "Altitude where god ray height falloff begins.", "0.0 - 1000.0 m" },
			{ "light_ray_add_reducer", "Reduces additive blowout when god rays overlap bright sky.", "0.5 - 8.0" },
			{ "light_ray_blit_size", "Blur/spread radius of god ray shafts.", "1.0 - 20.0" },
			{ "light_ray_length", "Length/stretch of volumetric light rays.", "1.0 - 25.0" },
			{ "fogray_contrast", "Contrast of volumetric fog rays.", "0.0 - 5.0" },
			{ "fogray_intensity", "Brightness of volumetric fog rays.", "0.0 - 5.0" },
			{ "fogray_density", "Density of volumetric fog ray scattering.", "0.0 - 5.0" },
			{ "fogray_nearfade", "Near fade distance for fog rays.", "0.0 - 100.0 m" },
			{ "fogray_farfade", "Far fade distance for fog rays.", "10.0 - 1000.0 m" },
			{ "fog_volume_light_range", "Range of volumetric fog around point/spot lights.", "0.0 - 100.0 m" },
			{ "fog_volume_light_fade", "Fade-out distance of volumetric light fog.", "0.0 - 100.0 m" },
			{ "fog_volume_light_intensity", "Brightness of light-emitting fog volumes.", "0.0 - 10.0" },
			{ "fog_volume_light_size", "Radius/size multiplier for fog light volumes.", "0.1 - 5.0" },

			// Fog & Haze
			{ "fog_start", "Distance from camera where distance fog begins.", "0.0 - 500.0 m" },
			{ "fog_density", "Thickness/opacity of distance fog.", "0.0 - 1.0+" },
			{ "fog_falloff", "Vertical height falloff rate of distance fog.", "0.0 - 5.0" },
			{ "fog_base_height", "World altitude where fog is thickest.", "-200.0 - 500.0 m" },
			{ "fog_alpha", "Maximum opacity cap for distance fog.", "0.0 - 1.0" },
			{ "fog_horizon_tint_scale", "How strongly fog tints toward the horizon sky color.", "0.0 - 2.0" },
			{ "fog_hdr", "HDR brightness multiplier for distance fog.", "0.1 - 5.0" },
			{ "fog_sun_lighting_calc_pow", "Exponent controlling forward-scattering glow around the sun in fog.", "1.0 - 32.0" },
			{ "fog_moon_lighting_calc_pow", "Exponent controlling forward-scattering glow around the moon in fog.", "1.0 - 32.0" },
			{ "fog_haze_density", "Density of low-altitude atmospheric haze.", "0.0 - 1.0+" },
			{ "fog_haze_alpha", "Maximum opacity of atmospheric haze.", "0.0 - 1.0" },
			{ "fog_haze_hdr", "HDR brightness multiplier for atmospheric haze.", "0.1 - 5.0" },
			{ "fog_haze_start", "Distance from camera where atmospheric haze begins.", "0.0 - 500.0 m" },
			{ "fog_shape_log_10_of_visibility", "Log10 visibility distance shaping fog density curve.", "1.0 - 5.0" },
			{ "fog_cut_off", "Cutoff distance where fog stops increasing.", "0.0 - 5000.0 m" },
			{ "far_clip", "Maximum draw distance for world geometry and sky.", "500.0 - 10000.0 m" },

			// Sky & Clouds
			{ "sky_hdr", "Master HDR brightness multiplier for the sky dome.", "0.1 - 10.0" },
			{ "sky_sun_disc_size", "Visual angular size of the sun disc.", "0.1 - 10.0" },
			{ "sky_sun_hdr", "HDR brightness of the sun disc.", "0.5 - 20.0" },
			{ "sky_sun_miephase", "Mie scattering phase (tightness of halo around the sun).", "0.0 - 1.0" },
			{ "sky_sun_miescatter", "Amount of Mie atmospheric scattering around the sun.", "0.0 - 5.0" },
			{ "sky_sun_mie_intensity_mult", "Multiplier for sun Mie scattering brightness.", "0.0 - 5.0" },
			{ "sky_sun_influence_radius", "Radius of sun glow across the sky dome.", "0.0 - 5.0" },
			{ "sky_sun_scatter_inten", "Overall sun-sky scattering intensity.", "0.0 - 5.0" },
			{ "sky_moon_disc_size", "Visual size of the moon disc.", "0.1 - 10.0" },
			{ "sky_moon_iten", "Brightness of the moon disc.", "0.0 - 10.0" },
			{ "sky_stars_iten", "Brightness/visibility of night sky stars.", "0.0 - 10.0" },
			{ "sky_cloud_overall_strength", "Master opacity/visibility of main cloud layer.", "0.0 - 2.0" },
			{ "sky_cloud_hdr", "HDR brightness multiplier for clouds.", "0.1 - 5.0" },
			{ "cloud_shadow_density", "Darkness of cloud shadows projected onto the ground.", "0.0 - 1.0" },
			{ "cloud_shadow_softness", "Edge softness of projected cloud shadows.", "0.0 - 1.0" },
			{ "cloud_shadow_opacity", "Overall opacity of cloud shadows.", "0.0 - 1.0" },

			// Reflections
			{ "reflection_lod_range_start", "Distance where reflection cubemap LOD starts fading.", "0.0 - 1000.0 m" },
			{ "reflection_lod_range_end", "Distance where reflection cubemap LOD finishes fading.", "0.0 - 2000.0 m" },
			{ "reflection_tweak_interior_amb", "Interior ambient brightness inside environment reflections.", "0.0 - 5.0" },
			{ "reflection_tweak_exterior_amb", "Exterior ambient brightness inside environment reflections.", "0.0 - 5.0" },
			{ "reflection_tweak_emissive", "Emissive brightness (lights/signs) inside reflections.", "0.0 - 10.0" },
			{ "reflection_tweak_directional", "Direct sun/moon brightness inside reflections.", "0.0 - 10.0" },
			{ "reflection_hdr_mult", "Master HDR multiplier for world reflections.", "0.0 - 5.0" },
			{ "mirror_reflection_local_light_intensity", "Brightness of local lights inside mirror reflections.", "0.0 - 5.0" },

			// Tone Mapping & Color Grading
			{ "postfx_exposure", "Base camera exposure offset (EV). Higher = brighter image.", "-4.0 - +4.0 EV" },
			{ "postfx_exposure_min", "Minimum auto-exposure clamp (prevents over-darkening).", "-6.0 - 0.0 EV" },
			{ "postfx_exposure_max", "Maximum auto-exposure clamp (prevents over-brightening).", "0.0 - 8.0 EV" },
			{ "postfx_bright_pass_thresh", "Luminance threshold above which pixels trigger bloom.", "0.0 - 3.0" },
			{ "postfx_bright_pass_thresh_width", "Soft transition width of the bloom threshold.", "0.0 - 2.0" },
			{ "postfx_intensity_bloom", "Overall bloom glow intensity.", "0.0 - 3.0" },
			{ "postfx_desaturation", "Color saturation (0.0 = grayscale, 1.0 = normal, >1.0 = vivid).", "0.0 - 2.0" },
			{ "postfx_tonemap_filmic_a", "Filmic curve shoulder strength (highlight compression).", "0.05 - 1.0" },
			{ "postfx_tonemap_filmic_b", "Filmic curve linear strength (midtone contrast).", "0.05 - 1.0" },
			{ "postfx_tonemap_filmic_c", "Filmic curve linear angle.", "0.01 - 1.0" },
			{ "postfx_tonemap_filmic_d", "Filmic curve toe strength (shadow contrast).", "0.01 - 1.0" },
			{ "postfx_tonemap_filmic_e", "Filmic curve toe numerator (shadow lift).", "0.0 - 0.2" },
			{ "postfx_tonemap_filmic_f", "Filmic curve toe denominator (black point).", "0.05 - 1.0" },
			{ "postfx_tonemap_filmic_w", "Filmic linear white point (higher = preserves bright highlights).", "1.0 - 16.0" },
			{ "temperature", "Color temperature shift (lower = cooler/blue, higher = warmer/amber).", "10.0 - 40.0" },

			// DOF, Blur & Lens FX
			{ "dof_far", "Distance where far Depth of Field blur begins.", "0.0 - 1000.0 m" },
			{ "dof_blur_mid", "Blur amount in the mid-ground DOF zone.", "0.0 - 1.0" },
			{ "dof_blur_far", "Blur amount in the far-ground DOF zone.", "0.0 - 1.0" },
			{ "dof_enable_hq", "Enables high-quality bokeh Depth of Field (0 = off, 1 = on).", "0.0 or 1.0" },
			{ "lens_dist_coeff", "Barrel/pincushion lens distortion coefficient.", "-1.0 - 1.0" },
			{ "chrom_aberration_coeff", "Primary chromatic aberration (RGB edge fringing) strength.", "0.0 - 0.1" },
			{ "lensflare_visibility", "Visibility/intensity of camera lens flares.", "0.0 - 2.0" },
			{ "postfx_vignetting_intensity", "Darkening intensity around screen corners.", "0.0 - 2.0" },
			{ "postfx_vignetting_radius", "Radius of the vignette clear center.", "0.1 - 20.0" },
			{ "postfx_noise", "Film grain / screen noise intensity.", "0.0 - 1.0" },
			{ "postfx_noise_size", "Scale/grain size of film noise.", "0.1 - 5.0" },

			// Shadows, SSAO & Coronas
			{ "dir_shadow_num_cascades", "Number of directional shadow map cascades (1 - 4).", "1.0 - 4.0" },
			{ "dir_shadow_distance_multiplier", "Multiplier for directional shadow draw distance.", "0.2 - 3.0" },
			{ "dir_shadow_softness", "Blur/softness of directional shadow edges.", "0.0 - 2.0" },
			{ "dir_shadow_cascade0_scale", "Resolution/range scale of the nearest shadow cascade.", "0.5 - 2.0" },
			{ "shadow_distance_mult", "Global shadow distance multiplier.", "0.2 - 3.0" },
			{ "ssao_inten", "Screen-Space Ambient Occlusion (contact shadow) intensity.", "0.0 - 10.0" },
			{ "ssao_type", "SSAO algorithm mode.", "0.0 - 2.0" },
			{ "ssao_cp_strength", "Crease/contact-point SSAO darkening strength.", "0.0 - 2.0" },
			{ "ssao_qs_strength", "Quarter-screen wide SSAO darkening strength.", "0.0 - 2.0" },
			{ "sprite_brightness", "Brightness of light coronas (streetlights, headlights).", "0.0 - 5.0" },
			{ "sprite_size", "Size multiplier for light coronas.", "0.0 - 5.0" },

			// Water, Heat Haze, Night Vision & LOD
			{ "water_reflection", "Enables planar water reflections (0 = off, 1 = on).", "0.0 or 1.0" },
			{ "water_reflection_far_clip", "Max draw distance for planar water reflections.", "50.0 - 2000.0 m" },
			{ "water_foam_intensity_mult", "Brightness/intensity of water surface foam.", "0.0 - 3.0" },
			{ "water_drying_speed_mult", "How fast wet surfaces dry after rain.", "0.1 - 5.0" },
			{ "wind_speed_mult", "Global wind speed multiplier (trees, cloth, particles).", "0.0 - 5.0" },
			{ "vehicle_dirt_mod", "Rate/visibility modifier for vehicle dirt buildup.", "0.0 - 2.0" },
			{ "lod_mult", "Master Level-of-Detail distance multiplier.", "0.5 - 3.0" },
			{ "lodlight_range_mult", "Draw distance multiplier for distant LOD street/building lights.", "0.5 - 3.0" },
			{ "entity_reject", "Distance/size threshold for culling small distant entities.", "0.0 - 5.0" },
			{ "enable_occlusion", "Enables/disables world occlusion culling.", "0.0 or 1.0" },
			{ "render_exterior", "Controls whether exterior world renders while inside an interior.", "0.0 or 1.0" }
		};
	}

	VarInfo describeVariable(const std::string& name)
	{
		for (const auto& e : kExactDocs)
		{
			if (_stricmp(name.c_str(), e.name) == 0)
				return { e.summary, e.range };
		}

		// Pattern-based fallbacks so every single variable has a clear, accurate explanation
		const int ch = tc_cat::colorChannel(name);
		if (ch >= 1 && ch <= 4)
		{
			const char* chName = (ch == 1) ? "Red" : (ch == 2) ? "Green" : (ch == 3) ? "Blue" : "Alpha";
			if (tc_cat::startsWith(name, "fog_"))
				return { "Color channel for atmospheric/distance fog.", (ch == 4) ? "0.0 - 1.0 (Alpha)" : "0.0 - 1.0+ (RGB)" };
			if (tc_cat::startsWith(name, "sky_"))
				return { "Color channel for sky dome, sun/moon, or cloud shading.", "0.0 - 1.0+ (HDR RGB)" };
			if (tc_cat::startsWith(name, "light_"))
				return { "Color channel for world/ambient light source.", "0.0 - 1.0+ (HDR RGB)" };
			if (tc_cat::startsWith(name, "postfx_grad_"))
				return { "Color channel for screen-space top/middle/bottom color gradient.", "0.0 - 1.0 (RGB)" };
			if (tc_cat::startsWith(name, "postfx_"))
				return { "Color channel for post-processing tint or vignette.", "0.0 - 1.0+ (RGB)" };
			if (tc_cat::startsWith(name, "nv_"))
				return { "Color channel for night-vision luminance tinting.", "0.0 - 1.0 (RGB)" };
			(void)chName;
			return { "RGB/Alpha color component for this visual effect.", "0.0 - 1.0+" };
		}

		if (tc_cat::startsWith(name, "water_reflection_lod_range_"))
			return { "Start/end distance for rendering a specific LOD tier in water reflections.", "meters" };
		if (tc_cat::startsWith(name, "postfx_tonemap_filmic_") && name.find("_bright") != std::string::npos)
			return { "Bright-scene filmic tone-mapping curve parameter (used when override_bright = 1).", "curve coeff" };
		if (tc_cat::startsWith(name, "postfx_grad_"))
			return { "Position/midpoint for the 3-stop screen color gradient.", "0.0 - 1.0" };
		if (tc_cat::startsWith(name, "postfx_scanline"))
			return { "Screen scanline overlay intensity, frequency, or scroll speed.", "0.0 - 10.0" };
		if (tc_cat::startsWith(name, "hh_"))
			return { "Heat haze shimmer parameter (range, UV distortion, or scroll frequency).", "effect unit" };
		if (tc_cat::startsWith(name, "nv_"))
			return { "Night-vision luminance curve, noise, or bloom parameter.", "0.0 - 2.0+" };
		if (tc_cat::startsWith(name, "sky_cloud_"))
			return { "Procedural cloud generation, density, or edge-lighting parameter.", "0.0 - 2.0+" };
		if (tc_cat::startsWith(name, "sky_small_cloud_"))
			return { "High-altitude wispy/small cloud layer density or detail parameter.", "0.0 - 2.0+" };
		if (tc_cat::startsWith(name, "sky_zenith_") || tc_cat::startsWith(name, "sky_azimuth_"))
			return { "Controls sky gradient blend position or intensity across zenith/horizon.", "0.0 - 2.0+" };
		if (tc_cat::startsWith(name, "fog_shape_"))
			return { "Height-fog shape altitude or layer weight.", "0.0 - 1.0 / m" };
		if (tc_cat::startsWith(name, "fog_shadow_"))
			return { "Controls how world shadows darken distance fog.", "0.0 - 1.0 / m" };
		if (tc_cat::startsWith(name, "dof_hq_") || tc_cat::startsWith(name, "bokeh_"))
			return { "High-quality Depth of Field near/far plane or bokeh brightness threshold.", "meters / factor" };
		if (tc_cat::startsWith(name, "environmental_blur_"))
			return { "Distance-based environmental blur range or blur radius.", "meters / px" };
		if (tc_cat::startsWith(name, "lod_mult_"))
			return { "Distance multiplier for a specific world geometry LOD tier.", "0.5 - 3.0" };
		if (tc_cat::startsWith(name, "sun_direction_") || tc_cat::startsWith(name, "moon_direction_"))
			return { "Manual X/Y/Z direction vector component when direction override is active.", "-1.0 - +1.0" };
		if (tc_cat::startsWith(name, "no_"))
			return { "Disables this weather/particle effect when set to 1.0.", "0.0 or 1.0" };
		if (tc_cat::startsWith(name, "particle_"))
			return { "Intensity multiplier for particle lighting or emissive brightness.", "0.0 - 5.0" };

		return { "Timecycle variable controlling in-game rendering for this weather/region.", "float" };
	}
}
