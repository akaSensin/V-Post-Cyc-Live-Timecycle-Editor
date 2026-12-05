#pragma once
#include <array>
#include <cctype>
#include <cstring>
#include <string>

enum class VarCategory : int
{
	All = 0,
	ModifiedOnly,
	SunMoonAndLighting,
	GodRaysAndVolumetrics,
	FogAndHaze,
	SkyAndClouds,
	ReflectionsAndMetals,
	ToneMappingAndColor,
	DepthOfFieldAndLens,
	WaterAndWeatherFX,
	HeatHazeAndNightVision,
	ShadowsAOAndSprites,
	LODAndOcclusion,
	Count
};

inline const char* categoryName(VarCategory c)
{
	switch (c)
	{
	case VarCategory::All:                    return "All Variables";
	case VarCategory::ModifiedOnly:           return "Modified Only";
	case VarCategory::SunMoonAndLighting:     return "Sun, Moon & Lighting";
	case VarCategory::GodRaysAndVolumetrics:  return "God Rays & Volumetrics";
	case VarCategory::FogAndHaze:             return "Fog & Atmospheric Haze";
	case VarCategory::SkyAndClouds:           return "Sky, Stars & Clouds";
	case VarCategory::ReflectionsAndMetals:   return "Reflections & Specular";
	case VarCategory::ToneMappingAndColor:    return "Tone Mapping & Color";
	case VarCategory::DepthOfFieldAndLens:    return "DOF, Blur & Lens FX";
	case VarCategory::WaterAndWeatherFX:      return "Water, Rain & Particles";
	case VarCategory::HeatHazeAndNightVision: return "Heat Haze & Night Vision";
	case VarCategory::ShadowsAOAndSprites:    return "Shadows, SSAO & Coronas";
	case VarCategory::LODAndOcclusion:        return "LOD, Clipping & Occlusion";
	default:                                  return "Unknown";
	}
}

inline const char* categoryDesc(VarCategory c)
{
	switch (c)
	{
	case VarCategory::All:
		return "Browse all 423 variables in this region. Use Search to filter by name.";
	case VarCategory::ModifiedOnly:
		return "Shows only variables you have edited in this region so you can review or reset them.";
	case VarCategory::SunMoonAndLighting:
		return "Directional sun/moon light, natural sky ambient, interior/exterior artificial lights, and ped lighting.";
	case VarCategory::GodRaysAndVolumetrics:
		return "Sun shafts (light_ray_*), volumetric fog lights, and fog-ray contrast/density.";
	case VarCategory::FogAndHaze:
		return "Distance fog, height falloff, horizon haze, and far clip distance.";
	case VarCategory::SkyAndClouds:
		return "Zenith/azimuth sky gradients, sun & moon discs, stars, and cloud layers/shadows.";
	case VarCategory::ReflectionsAndMetals:
		return "Environment/mirror reflections, vehicle specular highlights, ped rim light, and ambient wrap.";
	case VarCategory::ToneMappingAndColor:
		return "Exposure, bloom threshold, filmic tone-mapping curve, color correction, and sky/screen color gradients.";
	case VarCategory::DepthOfFieldAndLens:
		return "Depth of field, bokeh, lens distortion, chromatic aberration, lens flare, vignette, and noise/scanlines.";
	case VarCategory::WaterAndWeatherFX:
		return "Water fog/foam/drying, particle emissive/lighting, lightning, wind speed, and rain/weather toggles.";
	case VarCategory::HeatHazeAndNightVision:
		return "Heat shimmer (hh_*) distortion/range and night-vision luminance/color grading (nv_*).";
	case VarCategory::ShadowsAOAndSprites:
		return "Directional shadow cascades/softness, SSAO ambient occlusion, and distant light sprites/coronas.";
	case VarCategory::LODAndOcclusion:
		return "LOD distance multipliers, entity rejection, occlusion culling, exterior rendering, and light falloff.";
	default:
		return "";
	}
}

namespace tc_cat
{
	inline bool startsWith(const std::string& s, const char* prefix)
	{
		size_t n = std::strlen(prefix);
		return s.size() >= n && _strnicmp(s.c_str(), prefix, n) == 0;
	}

	inline bool equals(const std::string& s, const char* other)
	{
		return _stricmp(s.c_str(), other) == 0;
	}

	inline VarCategory classify(const std::string& name)
	{
		// God Rays & Volumetrics (check before general light_ and fog_)
		if (startsWith(name, "light_ray_") ||
			startsWith(name, "fog_volume_light_") ||
			startsWith(name, "fogray_") ||
			startsWith(name, "fogvolume_"))
			return VarCategory::GodRaysAndVolumetrics;

		// Reflections & Specular (check before general light_ and water_)
		if (startsWith(name, "reflection_") ||
			startsWith(name, "mirror_reflection_") ||
			startsWith(name, "water_reflection") ||
			equals(name, "water_specular_intensity") ||
			equals(name, "light_vehicle_second_spec_override") ||
			equals(name, "light_vehicle_intenity_scale") ||
			equals(name, "light_ped_rim_mult") ||
			equals(name, "light_amb_down_wrap"))
			return VarCategory::ReflectionsAndMetals;

		// Shadows, SSAO & Coronas
		if (startsWith(name, "dir_shadow_") ||
			equals(name, "shadow_distance_mult") ||
			startsWith(name, "ssao_") ||
			startsWith(name, "sprite_"))
			return VarCategory::ShadowsAOAndSprites;

		// Sun, Moon & Lighting
		if (startsWith(name, "light_dir_") ||
			startsWith(name, "light_directional_") ||
			startsWith(name, "light_natural_") ||
			startsWith(name, "light_artificial_") ||
			startsWith(name, "light_amb_occ_") ||
			equals(name, "light_amb_volumes_in_diffuse") ||
			equals(name, "light_ambient_bake_ramp") ||
			startsWith(name, "ped_light_") ||
			startsWith(name, "sun_direction_") ||
			startsWith(name, "moon_direction_") ||
			equals(name, "natural_ambient_multiplier") ||
			equals(name, "artificial_int_ambient_multiplier"))
			return VarCategory::SunMoonAndLighting;

		// Fog & Atmospheric Haze
		if (startsWith(name, "fog_") ||
			equals(name, "far_clip"))
			return VarCategory::FogAndHaze;

		// Sky, Stars & Clouds
		if (startsWith(name, "sky_") ||
			startsWith(name, "cloud_shadow_"))
			return VarCategory::SkyAndClouds;

		// DOF, Blur & Lens FX (check before general postfx_)
		if (startsWith(name, "dof_") ||
			startsWith(name, "bokeh_") ||
			startsWith(name, "environmental_blur_") ||
			startsWith(name, "lens_") ||
			equals(name, "lensflare_visibility") ||
			startsWith(name, "chrom_aberration_") ||
			startsWith(name, "blur_vignetting_") ||
			startsWith(name, "screen_blur_") ||
			startsWith(name, "postfx_vignetting_") ||
			startsWith(name, "postfx_noise") ||
			startsWith(name, "postfx_scanline"))
			return VarCategory::DepthOfFieldAndLens;

		// Tone Mapping & Color Grading
		if (startsWith(name, "postfx_") ||
			equals(name, "temperature"))
			return VarCategory::ToneMappingAndColor;

		// Heat Haze & Night Vision
		if (startsWith(name, "hh_") ||
			startsWith(name, "nv_"))
			return VarCategory::HeatHazeAndNightVision;

		// Water, Rain & Weather FX
		if (startsWith(name, "water_") ||
			startsWith(name, "particle_") ||
			startsWith(name, "vfxlightning_") ||
			startsWith(name, "no_") ||
			startsWith(name, "wind_") ||
			equals(name, "vehicle_dirt_mod"))
			return VarCategory::WaterAndWeatherFX;

		// LOD, Clipping & Occlusion (everything remaining)
		return VarCategory::LODAndOcclusion;
	}

	// Returns 0 for non-color, 1 for Red, 2 for Green, 3 for Blue, 4 for Alpha
	inline int colorChannel(const std::string& name)
	{
		if (name.size() < 5) return 0;
		auto endsWith = [&](const char* suf) {
			size_t n = std::strlen(suf);
			return name.size() >= n && _stricmp(name.c_str() + name.size() - n, suf) == 0;
		};
		if (endsWith("_col_r")) return 1;
		if (endsWith("_col_g")) return 2;
		if (endsWith("_col_b")) return 3;
		if (endsWith("_col_a")) return 4;

		// Only treat bare _r/_g/_b as color channels for known RGB prefixes (sky_plane_*, nv_color*Lum_*)
		if (startsWith(name, "sky_plane_") || startsWith(name, "nv_color"))
		{
			if (endsWith("_r")) return 1;
			if (endsWith("_g")) return 2;
			if (endsWith("_b")) return 3;
		}
		return 0;
	}

	// Strips _r/_g/_b/_a suffix to identify sibling RGB channels (e.g. "fog_col_r" -> "fog_col")
	inline std::string colorBasePrefix(const std::string& name)
	{
		if (colorChannel(name) == 0) return "";
		return name.substr(0, name.size() - 2);
	}

	inline constexpr std::array<const char*, 13> kKeyframeLabels = {
		"00:00 (Midnight)",
		"04:00 (Pre-Dawn)",
		"06:00 (Dawn)",
		"07:00 (Morning 1)",
		"08:00 (Morning 2)",
		"09:00 (Late AM)",
		"12:00 (Midday)",
		"14:00 (Afternoon)",
		"17:00 (Late PM)",
		"18:00 (Dusk)",
		"19:00 (Evening)",
		"20:00 (Night 1)",
		"22:00 (Night 2)"
	};

	inline constexpr std::array<int, 13> kKeyframeHours = {
		0, 4, 6, 7, 8, 9, 12, 14, 17, 18, 19, 20, 22
	};

	inline int hourToKeyframe(int hour)
	{
		int bestIdx = 0;
		int bestDist = 999;
		for (int i = 0; i < 13; ++i)
		{
			int d = hour - kKeyframeHours[i];
			if (d < 0) d = -d;
			if (d > 12) d = 24 - d;
			if (d < bestDist)
			{
				bestDist = d;
				bestIdx = i;
			}
		}
		return bestIdx;
	}
}
