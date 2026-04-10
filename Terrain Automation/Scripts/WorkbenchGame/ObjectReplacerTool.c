//==================================================================================================
// Object Replacer Tool
//==================================================================================================
// Batch-replace selected entities with a different prefab.
// Select entities in the World Editor, pick a target prefab, and click Replace.
// Optionally filter by source prefab to only replace specific entity types.
//
// Features:
//   - Source prefab filter (replace only matching entities, or all selected)
//   - Keep or randomize position, rotation, scale
//   - Full undo support (Ctrl+Z)
//   - Automatically selects newly created entities after replacement
//==================================================================================================

#ifdef WORKBENCH

[WorkbenchToolAttribute(
	name: "Object Replacer",
	description: "Batch-replace selected entities with a different prefab.\n" +
		"Select entities, pick target prefab, click Replace.\n" +
		"Ctrl+Z to undo.",
	wbModules: { "WorldEditor" },
	awesomeFontCode: 0xF362)]
class ObjectReplacerTool : WorldEditorTool
{
	//==============================================================================================
	// REPLACE
	//==============================================================================================
	[Attribute("", UIWidgets.ResourcePickerThumbnail, desc: "Source prefab filter (leave empty to replace all selected)", params: "et", category: "Replace")]
	protected ResourceName m_sSourcePrefab;

	[Attribute("", UIWidgets.ResourcePickerThumbnail, desc: "Target prefab (what to replace with)", params: "et", category: "Replace")]
	protected ResourceName m_sTargetPrefab;

	//==============================================================================================
	// OPTIONS
	//==============================================================================================
	[Attribute("true", UIWidgets.CheckBox, desc: "Keep original position", category: "Options")]
	protected bool m_bKeepPosition;

	[Attribute("true", UIWidgets.CheckBox, desc: "Keep original rotation", category: "Options")]
	protected bool m_bKeepRotation;

	[Attribute("true", UIWidgets.CheckBox, desc: "Keep original scale", category: "Options")]
	protected bool m_bKeepScale;

	[Attribute("false", UIWidgets.CheckBox, desc: "Randomize scale on swap", category: "Options")]
	protected bool m_bRandomizeScale;

	[Attribute("0.8", UIWidgets.Slider, desc: "Minimum random scale", params: "0.1 5.0 0.05", category: "Options")]
	protected float m_fScaleMin;

	[Attribute("1.2", UIWidgets.Slider, desc: "Maximum random scale", params: "0.1 5.0 0.05", category: "Options")]
	protected float m_fScaleMax;

	//==============================================================================================
	// SETTINGS
	//==============================================================================================
	[Attribute("1", UIWidgets.ComboBox, desc: "Console log detail",
		enums: { ParamEnum("Silent", "0"), ParamEnum("Normal", "1"), ParamEnum("Verbose", "2") },
		category: "Settings")]
	protected int m_iVerbosity;

	//==============================================================================================
	// TOOL LIFECYCLE
	//==============================================================================================
	override void OnActivate()
	{
		Log("Object Replacer activated. Select entities, pick a target prefab, and click Replace Selected.");
	}

	override void OnDeActivate()
	{
		// Nothing to clean up
	}

	//==============================================================================================
	// BUTTONS
	//==============================================================================================
	[ButtonAttribute("Replace Selected")]
	void ReplaceSelectedButton()
	{
		PerformReplacement();
	}

	[ButtonAttribute("Count Matches")]
	void CountMatchesButton()
	{
		CountMatches();
	}

	//==============================================================================================
	// COUNT MATCHES
	//==============================================================================================
	protected void CountMatches()
	{
		if (!m_API)
		{
			Log("No API available!", LogLevel.ERROR);
			return;
		}

		int selectedCount = m_API.GetSelectedEntitiesCount();
		if (selectedCount == 0)
		{
			Log("No entities selected! Select entities in the World Editor first.", LogLevel.WARNING);
			return;
		}

		int matchCount = 0;
		bool hasFilter = (m_sSourcePrefab != "");

		for (int i = 0; i < selectedCount; i++)
		{
			IEntitySource src = m_API.GetSelectedEntity(i);
			if (!src)
				continue;

			if (hasFilter)
			{
				if (src.GetResourceName() != m_sSourcePrefab)
					continue;
			}

			matchCount++;
		}

		if (hasFilter)
			Log(string.Format("Found %1 matching entities out of %2 selected (filter: %3).",
				matchCount, selectedCount, m_sSourcePrefab), LogLevel.NORMAL, true);
		else
			Log(string.Format("All %1 selected entities match (no source filter).",
				matchCount), LogLevel.NORMAL, true);
	}

	//==============================================================================================
	// REPLACEMENT LOGIC
	//==============================================================================================
	protected void PerformReplacement()
	{
		Log("=== Object Replacer: Starting Replacement ===", LogLevel.NORMAL, true);

		if (!m_API)
		{
			Log("No API available!", LogLevel.ERROR);
			return;
		}

		// Validate target prefab
		if (m_sTargetPrefab == "")
		{
			Log("Target prefab is not set! Pick a prefab to replace with.", LogLevel.ERROR);
			return;
		}

		int selectedCount = m_API.GetSelectedEntitiesCount();
		if (selectedCount == 0)
		{
			Log("No entities selected! Select entities in the World Editor first.", LogLevel.ERROR);
			return;
		}

		bool hasFilter = (m_sSourcePrefab != "");

		//----------------------------------------------------------
		// First pass: collect data from all matching entities
		//----------------------------------------------------------
		ref array<IEntitySource> toReplace = new array<IEntitySource>();
		ref array<vector> positions = new array<vector>();
		ref array<vector> rotations = new array<vector>();
		ref array<float> scales = new array<float>();

		for (int i = 0; i < selectedCount; i++)
		{
			IEntitySource src = m_API.GetSelectedEntity(i);
			if (!src)
				continue;

			// Check source prefab filter
			if (hasFilter)
			{
				if (src.GetResourceName() != m_sSourcePrefab)
					continue;
			}

			// Get IEntity for transform data
			IEntity ent = m_API.SourceToEntity(src);
			if (!ent)
			{
				Log(string.Format("Skipping entity %1 — could not resolve to IEntity.", i), LogLevel.VERBOSE);
				continue;
			}

			// Read position
			vector pos = ent.GetOrigin();

			// Read angles from transform matrix
			vector mat[4];
			ent.GetTransform(mat);
			vector angles = Math3D.MatrixToAngles(mat);

			// Read scale from entity source
			float scale = 1.0;
			string scaleStr;
			bool hasScale = src.Get("scale", scaleStr);
			if (hasScale && scaleStr != "")
				scale = scaleStr.ToFloat();
			if (scale <= 0)
				scale = 1.0;

			// Store collected data
			toReplace.Insert(src);
			positions.Insert(pos);
			rotations.Insert(angles);
			scales.Insert(scale);
		}

		int matchCount = toReplace.Count();
		if (matchCount == 0)
		{
			if (hasFilter)
				Log(string.Format("No matching entities found for source prefab: %1", m_sSourcePrefab), LogLevel.WARNING);
			else
				Log("No valid entities to replace.", LogLevel.WARNING);
			return;
		}

		Log(string.Format("Replacing %1 entities with: %2", matchCount, m_sTargetPrefab));

		//----------------------------------------------------------
		// Second pass: delete old and create new
		//----------------------------------------------------------
		int layerId = m_API.GetCurrentEntityLayerId();

		bool manageAction = m_API.BeginEntityAction("Object Replace");

		ref array<IEntitySource> newSources = new array<IEntitySource>();
		int successCount = 0;

		for (int i = 0; i < matchCount; i++)
		{
			// Delete old entity
			m_API.DeleteEntity(toReplace[i]);

			// Determine position
			vector pos = positions[i];
			if (!m_bKeepPosition)
			{
				// Still spawn at the same location — "don't keep" means we could
				// randomize, but for a replacer the position should remain.
				// This flag is here for future extension; currently position is always kept.
			}

			// Create new entity
			IEntitySource newSrc = m_API.CreateEntity(m_sTargetPrefab, "", layerId, null, pos, vector.Zero);
			if (!newSrc)
				continue;

			// Handle RELATIVE_Y: if entity has this flag, store Y as offset from terrain
			float finalY = pos[1];
			int flags = 0;
			newSrc.Get("Flags", flags);
			if (flags & EntityFlags.RELATIVE_Y)
			{
				float terrainY = m_API.GetTerrainSurfaceY(pos[0], pos[2]);
				finalY = pos[1] - terrainY;
			}

			// Set coords
			m_API.SetVariableValue(newSrc, null, "coords", string.Format("%1 %2 %3", pos[0], finalY, pos[2]));

			// Set rotation
			if (m_bKeepRotation)
			{
				vector rot = rotations[i];
				m_API.SetVariableValue(newSrc, null, "angles", string.Format("%1 %2 %3", rot[1], rot[0], rot[2]));
			}
			else
			{
				float randomYaw = Math.RandomFloat(0, 360);
				m_API.SetVariableValue(newSrc, null, "angles", string.Format("%1 %2 %3", 0, randomYaw, 0));
			}

			// Set scale
			float finalScale = 1.0;
			if (m_bRandomizeScale)
				finalScale = TerrainUtils.GetRandomScale(m_fScaleMin, m_fScaleMax);
			else if (m_bKeepScale)
				finalScale = scales[i];

			if (finalScale != 1)
				m_API.SetVariableValue(newSrc, null, "scale", finalScale.ToString());

			newSources.Insert(newSrc);
			successCount++;
		}

		if (manageAction)
			m_API.EndEntityAction();

		// Select all newly created entities
		if (newSources.Count() > 0)
		{
			m_API.ClearEntitySelection();
			foreach (IEntitySource src : newSources)
			{
				if (src)
					m_API.AddToEntitySelection(src);
			}
		}

		Log(string.Format("=== Complete! Replaced %1 entities. ===", successCount), LogLevel.NORMAL, true);
	}

	//==============================================================================================
	// LOGGING
	//==============================================================================================
	protected void Log(string message, LogLevel level = LogLevel.NORMAL, bool forceShow = false)
	{
		int minVerb = 1;
		if (level == LogLevel.VERBOSE)
			minVerb = 2;
		TerrainUtils.Log("ObjectReplacer", message, m_iVerbosity, minVerb, level, forceShow);
	}
}

#endif
