//==================================================================================================
// AutoDecoratorPalette - Weighted Prefab Palette System
//==================================================================================================
// Each palette entry defines a prefab with per-item weight, scale, spacing,
// height offset, and terrain alignment. Used by AutoDecorator for rich,
// multi-species biome generation.
//==================================================================================================

#ifdef WORKBENCH

// Simple prefab wrapper with thumbnail preview for Custom List mode
[BaseContainerProps(), BaseContainerCustomTitleField("m_sPrefab")]
class AutoDecoratorCustomPrefab
{
	[Attribute("", UIWidgets.ResourcePickerThumbnail, desc: "Prefab to spawn", params: "et")]
	ResourceName m_sPrefab;

	bool IsValid()
	{
		return m_sPrefab != "";
	}
}

// Full palette entry with weight, scale, slope, alignment for Palette mode
[BaseContainerProps(), BaseContainerCustomTitleField("m_sPrefab")]
class AutoDecoratorPaletteEntry
{
	[Attribute("", UIWidgets.ResourcePickerThumbnail, desc: "Prefab to spawn", params: "et")]
	ResourceName m_sPrefab;

	[Attribute("1.0", UIWidgets.Slider, desc: "Spawn weight (higher = more frequent). Relative to other entries.", params: "0.01 10.0 0.01")]
	float m_fWeight;

	[Attribute("0.8", UIWidgets.Slider, desc: "Minimum random scale for this prefab", params: "0.1 5.0 0.05")]
	float m_fScaleMin;

	[Attribute("1.2", UIWidgets.Slider, desc: "Maximum random scale for this prefab", params: "0.1 5.0 0.05")]
	float m_fScaleMax;

	[Attribute("-1", UIWidgets.Slider, desc: "Min distance override (-1 = use global setting)", params: "-1 200 0.5")]
	float m_fMinDistanceOverride;

	[Attribute("0.0", UIWidgets.Slider, desc: "Height offset override for this prefab", params: "-10 10 0.1")]
	float m_fHeightOffset;

	[Attribute("false", UIWidgets.CheckBox, desc: "Align pitch/roll to terrain slope (good for rocks, ground clutter)")]
	bool m_bAlignToSlope;

	[Attribute("0", UIWidgets.Slider, desc: "Min terrain slope (degrees) where this prefab can spawn", params: "0 90 1")]
	float m_fSlopeMin;

	[Attribute("90", UIWidgets.Slider, desc: "Max terrain slope (degrees) where this prefab can spawn", params: "0 90 1")]
	float m_fSlopeMax;

	// Get the effective scale (delegates to shared utility)
	float GetRandomScale()
	{
		return TerrainUtils.GetRandomScale(m_fScaleMin, m_fScaleMax);
	}

	// Check if this entry is valid (has a prefab assigned)
	bool IsValid()
	{
		return m_sPrefab != "";
	}
}

#endif
