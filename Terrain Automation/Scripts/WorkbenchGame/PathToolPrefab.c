//==================================================================================================
// PathToolPrefab - Weighted Prefab Entry for Path Decorator
//==================================================================================================
// Each entry defines a prefab with weight and scale range.
// Used by PathDecoratorTool for weighted random selection along a path.
//==================================================================================================

#ifdef WORKBENCH

[BaseContainerProps(), BaseContainerCustomTitleField("m_sPrefab")]
class PathToolPrefab
{
	[Attribute("", UIWidgets.ResourcePickerThumbnail, desc: "Prefab to scatter along the path", params: "et")]
	ResourceName m_sPrefab;

	[Attribute("1.0", UIWidgets.Slider, desc: "Spawn weight (higher = more frequent)", params: "0.01 10.0 0.01")]
	float m_fWeight;

	[Attribute("0.8", UIWidgets.Slider, desc: "Minimum random scale for this prefab", params: "0.1 5.0 0.05")]
	float m_fScaleMin;

	[Attribute("1.2", UIWidgets.Slider, desc: "Maximum random scale for this prefab", params: "0.1 5.0 0.05")]
	float m_fScaleMax;

	// Get random scale within range (delegates to shared utility)
	float GetRandomScale()
	{
		return TerrainUtils.GetRandomScale(m_fScaleMin, m_fScaleMax);
	}

	bool IsValid()
	{
		return m_sPrefab != "";
	}
}

#endif
