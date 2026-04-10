//==================================================================================================
// Forest Featherer Tool
//==================================================================================================
// Detect forest edges in a selection and create natural transitions by thinning
// and shrinking edge objects. Analyzes neighbor density to identify boundary
// entities, then removes a percentage and scales down survivors for soft edges.
//
// Usage:
//   1. Select a group of trees in the World Editor
//   2. Activate the Forest Featherer tool
//   3. Adjust feathering depth, thin %, and edge scale
//   4. Click "Feather Edges" (or "Preview Edge Detection" to inspect first)
//   5. Ctrl+Z to undo
//==================================================================================================

#ifdef WORKBENCH

[WorkbenchToolAttribute(
	name: "Forest Featherer",
	description: "Create natural forest boundaries.\nSelect a group of trees, click Feather Edges.\nCtrl+Z to undo.",
	wbModules: { "WorldEditor" },
	awesomeFontCode: 0xF1B3)]
class ForestFeathererTool : WorldEditorTool
{
	//==============================================================================================
	// FEATHERING
	//==============================================================================================
	[Attribute("15", UIWidgets.Slider, desc: "How deep into the forest the feathering extends (meters)", params: "2 100 1", category: "Feathering")]
	protected float m_fFeatherDepth;

	[Attribute("50", UIWidgets.Slider, desc: "Percentage of edge entities to remove", params: "0 90 5", category: "Feathering")]
	protected int m_iThinPercent;

	[Attribute("0.6", UIWidgets.Slider, desc: "Scale factor for edge entities (1.0 = no change)", params: "0.3 1.0 0.05", category: "Feathering")]
	protected float m_fEdgeScaleFactor;

	[Attribute("true", UIWidgets.CheckBox, desc: "Scale reduction is gradual (outer = smallest)", category: "Feathering")]
	protected bool m_bGradualScale;

	//==============================================================================================
	// SETTINGS
	//==============================================================================================
	[Attribute("true", UIWidgets.CheckBox, desc: "Skip terrain entities in the selection", category: "Settings")]
	protected bool m_bSkipTerrain;

	[Attribute("1", UIWidgets.ComboBox, desc: "Console log detail",
		enums: { ParamEnum("Silent", "0"), ParamEnum("Normal", "1"), ParamEnum("Verbose", "2") },
		category: "Settings")]
	protected int m_iVerbosity;

	//==============================================================================================
	// INTERNAL STATE (populated by CollectSelectionData)
	//==============================================================================================
	protected ref array<IEntitySource> m_aSources;
	protected ref array<vector> m_aPositions;
	protected ref array<int> m_aNeighborCounts;
	protected float m_fAvgNeighbors;

	//==============================================================================================
	// TOOL LIFECYCLE
	//==============================================================================================
	override void OnActivate()
	{
		Log("Forest Featherer activated. Select trees, then click Feather Edges.");
	}

	override void OnDeActivate()
	{
		// Nothing to clean up
	}

	//==============================================================================================
	// BUTTONS
	//==============================================================================================
	[ButtonAttribute("Feather Edges")]
	void FeatherEdgesButton()
	{
		PerformFeathering();
	}

	[ButtonAttribute("Preview Edge Detection")]
	void PreviewEdgesButton()
	{
		PreviewEdges();
	}

	//==============================================================================================
	// SHARED: Collect selected entities and compute neighbor data
	//==============================================================================================
	protected bool CollectSelectionData()
	{
		m_aSources = new array<IEntitySource>();
		m_aPositions = new array<vector>();
		m_aNeighborCounts = new array<int>();
		m_fAvgNeighbors = 0;

		if (!m_API)
		{
			Log("No API available!", LogLevel.ERROR);
			return false;
		}

		int selCount = m_API.GetSelectedEntitiesCount();
		if (selCount < 3)
		{
			Log("Need at least 3 selected entities.", LogLevel.WARNING);
			return false;
		}

		for (int i = 0; i < selCount; i++)
		{
			IEntitySource src = m_API.GetSelectedEntity(i);
			if (!src)
				continue;

			IEntity ent = m_API.SourceToEntity(src);
			if (!ent)
				continue;

			if (m_bSkipTerrain && ent.IsInherited(GenericTerrainEntity))
				continue;

			m_aSources.Insert(src);
			m_aPositions.Insert(ent.GetOrigin());
		}

		int entityCount = m_aSources.Count();
		if (entityCount < 3)
		{
			Log("Fewer than 3 valid (non-terrain) entities in selection.", LogLevel.WARNING);
			return false;
		}

		// Compute neighbor counts
		m_aNeighborCounts.Resize(entityCount);
		float depthSq = m_fFeatherDepth * m_fFeatherDepth;

		for (int i = 0; i < entityCount; i++)
		{
			int count = 0;
			for (int j = 0; j < entityCount; j++)
			{
				if (i == j)
					continue;
				float dx = m_aPositions[i][0] - m_aPositions[j][0];
				float dz = m_aPositions[i][2] - m_aPositions[j][2];
				if (dx * dx + dz * dz <= depthSq)
					count++;
			}
			m_aNeighborCounts[i] = count;
		}

		// Compute average
		float total = 0;
		for (int i = 0; i < entityCount; i++)
			total += m_aNeighborCounts[i];

		m_fAvgNeighbors = total / entityCount;
		if (m_fAvgNeighbors < 1)
			m_fAvgNeighbors = 1;

		return true;
	}

	//==============================================================================================
	// PREVIEW EDGE DETECTION
	//==============================================================================================
	protected void PreviewEdges()
	{
		if (!CollectSelectionData())
			return;

		int entityCount = m_aSources.Count();
		float edgeThreshold = m_fAvgNeighbors * 0.6;
		int edgeCount = 0;

		for (int i = 0; i < entityCount; i++)
		{
			if (m_aNeighborCounts[i] < edgeThreshold)
				edgeCount++;
		}

		Log(string.Format("Preview: %1 total, %2 edge, %3 interior (threshold: < %4 neighbors)",
			entityCount, edgeCount, entityCount - edgeCount, edgeThreshold), LogLevel.NORMAL, true);
	}

	//==============================================================================================
	// PERFORM FEATHERING
	//==============================================================================================
	protected void PerformFeathering()
	{
		if (!CollectSelectionData())
			return;

		int entityCount = m_aSources.Count();
		float edgeThreshold = m_fAvgNeighbors * 0.6;

		Log(string.Format("Processing %1 entities...", entityCount));

		bool manageAction = m_API.BeginEntityAction("Forest Feather");

		int thinnedCount = 0;
		int rescaledCount = 0;
		float thinChance = m_iThinPercent / 100.0;

		for (int i = entityCount - 1; i >= 0; i--)
		{
			if (m_aNeighborCounts[i] >= edgeThreshold)
				continue;

			float edgeRatio = m_aNeighborCounts[i] / m_fAvgNeighbors;

			if (Math.RandomFloat(0, 1) < thinChance)
			{
				m_API.DeleteEntity(m_aSources[i]);
				thinnedCount++;
				continue;
			}

			float currentScale = 1.0;
			string scaleStr;
			if (m_aSources[i].Get("scale", scaleStr))
			{
				if (scaleStr != "")
					currentScale = scaleStr.ToFloat();
			}

			float scaleFactor;
			if (m_bGradualScale)
				scaleFactor = m_fEdgeScaleFactor + edgeRatio * (1.0 - m_fEdgeScaleFactor);
			else
				scaleFactor = m_fEdgeScaleFactor;

			float newScale = currentScale * scaleFactor;
			m_API.SetVariableValue(m_aSources[i], null, "scale", newScale.ToString());
			rescaledCount++;
		}

		if (manageAction)
			m_API.EndEntityAction();

		Log(string.Format("Feathered: removed %1, rescaled %2 edge entities.", thinnedCount, rescaledCount), LogLevel.NORMAL, true);
	}

	//==============================================================================================
	// LOGGING
	//==============================================================================================
	protected void Log(string message, LogLevel level = LogLevel.NORMAL, bool forceShow = false)
	{
		int minVerb = 1;
		if (level == LogLevel.VERBOSE)
			minVerb = 2;
		TerrainUtils.Log("ForestFeatherer", message, m_iVerbosity, minVerb, level, forceShow);
	}
}

#endif
