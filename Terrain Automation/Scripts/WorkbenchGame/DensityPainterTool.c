//==================================================================================================
// DensityPainterTool - Thin or Thicken Existing Decoration
//==================================================================================================
// Interactive brush tool for adjusting the density of existing decoration entities.
// Thin mode removes a percentage of entities in the brush area.
// Thicken mode adds new entities using prefabs sampled from existing nearby objects.
//
// Controls:
//   Left Click + Drag  = Modify density (thin or thicken)
//   Ctrl + Scroll       = Adjust brush radius
//   Hold SPACE          = Toggle between Thin and Thicken modes
//   Ctrl + Z            = Undo last stroke
//==================================================================================================

#ifdef WORKBENCH

[WorkbenchToolAttribute(
	name: "Density Painter",
	description: "Thin or thicken existing decoration.\nLeft-click = modify density, Ctrl+Scroll = radius.\nHold SPACE = switch mode. Ctrl+Z to undo.",
	wbModules: { "WorldEditor" },
	awesomeFontCode: 0xF043)]
class DensityPainterTool : WorldEditorTool
{
	//==============================================================================================
	// CONSTANTS
	//==============================================================================================
	protected static const float RADIUS_MIN = 5.0;
	protected static const float RADIUS_MAX = 500.0;
	protected static const float RADIUS_STEP = 2.0;
	protected static const float PAINT_SPACING_RATIO = 0.5;
	protected static const int COLOR_THIN = 0xFFFF5050;
	protected static const int COLOR_THICKEN = 0xFFFFAA00;

	//==============================================================================================
	// BRUSH
	//==============================================================================================
	[Attribute("30", UIWidgets.Slider, desc: "Brush radius in meters (Ctrl+Scroll to adjust)", params: "5 500 1", category: "Brush")]
	protected float m_fBrushRadius;

	//==============================================================================================
	// MODE
	//==============================================================================================
	[Attribute("0", UIWidgets.ComboBox, desc: "What the brush does when you paint",
		enums: { ParamEnum("Thin (remove %)", "0"), ParamEnum("Thicken (add more)", "1") },
		category: "Mode")]
	protected int m_iMode;

	[Attribute("30", UIWidgets.Slider, desc: "Percentage of entities to remove per stroke", params: "5 95 5", category: "Mode")]
	protected int m_iThinPercent;

	[Attribute("5.0", UIWidgets.Slider, desc: "Min distance for new entities in Thicken mode", params: "1 50 0.5", category: "Mode")]
	protected float m_fThickenMinDist;

	[Attribute("0.5", UIWidgets.Slider, desc: "How much to add in Thicken mode (higher = more entities)", params: "0.1 2.0 0.1", category: "Mode")]
	protected float m_fThickenDensity;

	[Attribute("0.8", UIWidgets.Slider, desc: "Minimum random scale for thickened entities", params: "0.1 5.0 0.05", category: "Mode")]
	protected float m_fThickenScaleMin;

	[Attribute("1.2", UIWidgets.Slider, desc: "Maximum random scale for thickened entities", params: "0.1 5.0 0.05", category: "Mode")]
	protected float m_fThickenScaleMax;

	//==============================================================================================
	// SETTINGS
	//==============================================================================================
	[Attribute("true", UIWidgets.CheckBox, desc: "Skip terrain entity when querying (almost always want this on)", category: "Settings")]
	protected bool m_bSkipTerrain;

	[Attribute("1", UIWidgets.ComboBox, desc: "Console log detail",
		enums: { ParamEnum("Silent", "0"), ParamEnum("Normal", "1"), ParamEnum("Verbose", "2") },
		category: "Settings")]
	protected int m_iVerbosity;

	//==============================================================================================
	// INTERNAL STATE
	//==============================================================================================
	protected ref Shape m_BrushShape;
	protected bool m_bMouseHeld;
	protected bool m_bManageEditAction;
	protected vector m_vLastMousePos;
	protected vector m_vLastPaintPos;
	protected int m_iStrokeModified;
	protected ref array<IEntitySource> m_aCreatedSources;
	protected BaseWorld m_World;
	protected bool m_bCollisionDetected;

	//==============================================================================================
	// TOOL LIFECYCLE
	//==============================================================================================
	override void OnActivate()
	{
		m_aCreatedSources = new array<IEntitySource>();
		m_bMouseHeld = false;
		m_iStrokeModified = 0;

		if (m_API)
			m_World = m_API.GetWorld();

		Log("Density Painter activated. Left-click to modify density, Ctrl+Scroll for radius, SPACE to toggle mode.");
	}

	//----------------------------------------------------------------------------------------------
	override void OnDeActivate()
	{
		m_BrushShape = null;
		m_bMouseHeld = false;

		if (m_bManageEditAction && m_API)
		{
			m_API.EndEntityAction();
			m_bManageEditAction = false;
		}
	}

	//==============================================================================================
	// MOUSE EVENTS
	//==============================================================================================
	override void OnMouseMoveEvent(float x, float y)
	{
		if (!m_API)
			return;

		vector traceStart, traceEnd, traceDir;
		if (!m_API.TraceWorldPos(x, y, TraceFlags.WORLD, traceStart, traceEnd, traceDir))
			return;

		m_vLastMousePos = traceEnd;
		UpdateBrushPreview(traceEnd);

		// Paint while dragging
		if (m_bMouseHeld)
		{
			float paintSpacing = m_fBrushRadius * PAINT_SPACING_RATIO;
			if (vector.DistanceXZ(traceEnd, m_vLastPaintPos) >= paintSpacing)
			{
				ModifyAtPosition(traceEnd);
				m_vLastPaintPos = traceEnd;
			}
		}
	}

	//----------------------------------------------------------------------------------------------
	override void OnMousePressEvent(float x, float y, WETMouseButtonFlag buttons)
	{
		if (buttons != WETMouseButtonFlag.LEFT)
			return;

		if (!m_API)
			return;

		vector traceStart, traceEnd, traceDir;
		if (!m_API.TraceWorldPos(x, y, TraceFlags.WORLD, traceStart, traceEnd, traceDir))
			return;

		m_bMouseHeld = true;
		m_vLastPaintPos = traceEnd;
		m_iStrokeModified = 0;
		m_aCreatedSources.Clear();

		// Begin undo action — try to start our own action.
		// If one is already in progress, BeginEntityAction returns false safely.
		// We only call EndEntityAction if Begin returned true (we own it).
		m_bManageEditAction = m_API.BeginEntityAction("Density Painter Stroke");

		// Apply at click position
		ModifyAtPosition(traceEnd);
	}

	//----------------------------------------------------------------------------------------------
	override void OnMouseReleaseEvent(float x, float y, WETMouseButtonFlag buttons)
	{
		if (buttons != WETMouseButtonFlag.LEFT)
			return;

		m_bMouseHeld = false;

		// End undo action
		if (m_bManageEditAction)
		{
			m_API.EndEntityAction();
			m_bManageEditAction = false;
		}

		// Report results
		if (m_iStrokeModified > 0)
		{
			if (m_iMode == 0)
				Log(string.Format("Thinned %1 entities this stroke.", m_iStrokeModified));
			else
				Log(string.Format("Thickened by %1 entities this stroke.", m_iStrokeModified));
		}

		// Select created entities in thicken mode
		if (m_iMode == 1 && m_aCreatedSources.Count() > 0)
		{
			m_API.ClearEntitySelection();
			foreach (IEntitySource src : m_aCreatedSources)
			{
				if (src)
					m_API.AddToEntitySelection(src);
			}
		}
	}

	//==============================================================================================
	// SCROLL WHEEL
	//==============================================================================================
	override void OnWheelEvent(int delta)
	{
		if (!GetModifierKeyState(ModifierKey.CONTROL))
			return;

		float steps = delta / 120.0;
		m_fBrushRadius = Math.Clamp(m_fBrushRadius + steps * RADIUS_STEP, RADIUS_MIN, RADIUS_MAX);
		UpdateBrushPreview(m_vLastMousePos);
		UpdatePropertyPanel();
	}

	//==============================================================================================
	// KEY EVENTS
	//==============================================================================================
	override void OnKeyPressEvent(KeyCode key, bool isAutoRepeat)
	{
		if (key == KeyCode.KC_SPACE)
		{
			// Toggle mode: Thin <-> Thicken
			if (m_iMode == 0)
				m_iMode = 1;
			else
				m_iMode = 0;

			UpdateBrushPreview(m_vLastMousePos);
			UpdatePropertyPanel();
		}
	}

	//----------------------------------------------------------------------------------------------
	override void OnKeyReleaseEvent(KeyCode key, bool isAutoRepeat)
	{
		if (key == KeyCode.KC_SPACE)
		{
			// Toggle back
			if (m_iMode == 0)
				m_iMode = 1;
			else
				m_iMode = 0;

			UpdateBrushPreview(m_vLastMousePos);
			UpdatePropertyPanel();
		}
	}

	//==============================================================================================
	// BRUSH PREVIEW
	//==============================================================================================
	protected void UpdateBrushPreview(vector pos)
	{
		m_BrushShape = null;

		if (pos == vector.Zero)
			return;

		vector drawPos = pos;
		drawPos[1] = drawPos[1] + 0.3;

		int color;
		if (m_iMode == 0)
			color = COLOR_THIN;
		else
			color = COLOR_THICKEN;

		m_BrushShape = CreateCircle(drawPos, vector.Up, m_fBrushRadius, color, 50, ShapeFlags.NOZBUFFER);
	}

	//==============================================================================================
	// MODIFY DISPATCHER
	//==============================================================================================
	protected void ModifyAtPosition(vector center)
	{
		if (m_iMode == 0)
			ThinAtPosition(center);
		else
			ThickenAtPosition(center);
	}

	//==============================================================================================
	// THIN MODE
	//==============================================================================================
	protected void ThinAtPosition(vector center)
	{
		if (!m_World)
			m_World = m_API.GetWorld();

		if (!m_World)
			return;

		// Query entities in brush radius
		array<IEntity> entities = SCR_WorldEditorToolHelper.QueryEntitiesBySphere(m_World, center, m_fBrushRadius);
		if (!entities || entities.IsEmpty())
			return;

		// Collect non-terrain candidates
		ref array<IEntitySource> candidates = new array<IEntitySource>();
		foreach (IEntity ent : entities)
		{
			if (!ent)
				continue;

			// Skip terrain entity
			if (m_bSkipTerrain && ent.IsInherited(GenericTerrainEntity))
				continue;

			IEntitySource src = m_API.EntityToSource(ent);
			if (src)
				candidates.Insert(src);
		}

		if (candidates.IsEmpty())
			return;

		// Calculate how many to remove
		int toRemove = (candidates.Count() * m_iThinPercent) / 100;
		if (toRemove < 1)
			toRemove = 1;

		// Fisher-Yates partial shuffle to randomly pick toRemove candidates
		for (int i = 0; i < toRemove && i < candidates.Count(); i++)
		{
			int j = Math.RandomInt(i, candidates.Count());
			// Swap candidates[i] and candidates[j]
			IEntitySource temp = candidates[i];
			candidates[i] = candidates[j];
			candidates[j] = temp;
		}

		// Delete the first toRemove candidates
		int deleted = 0;
		for (int i = 0; i < toRemove && i < candidates.Count(); i++)
		{
			IEntitySource src = candidates[i];
			if (src)
			{
				m_API.DeleteEntity(src);
				deleted++;
			}
		}

		m_iStrokeModified += deleted;
	}

	//==============================================================================================
	// THICKEN MODE
	//==============================================================================================
	protected void ThickenAtPosition(vector center)
	{
		if (!m_World)
			m_World = m_API.GetWorld();

		if (!m_World)
			return;

		// Query existing entities in brush
		array<IEntity> entities = SCR_WorldEditorToolHelper.QueryEntitiesBySphere(m_World, center, m_fBrushRadius);

		// Collect unique prefab resource names from non-terrain entities
		ref array<string> prefabNames = new array<string>();
		if (entities)
		{
			foreach (IEntity ent : entities)
			{
				if (!ent)
					continue;

				if (m_bSkipTerrain && ent.IsInherited(GenericTerrainEntity))
					continue;

				IEntitySource src = m_API.EntityToSource(ent);
				if (!src)
					continue;

				string resName = src.GetResourceName();
				if (resName == "")
					continue;

				// Check if already in list
				bool found = false;
				foreach (string existing : prefabNames)
				{
					if (existing == resName)
					{
						found = true;
						break;
					}
				}

				if (!found)
					prefabNames.Insert(resName);
			}
		}

		if (prefabNames.IsEmpty())
			return;

		// Calculate max points from area, minDist, and density
		float area = Math.PI * m_fBrushRadius * m_fBrushRadius;
		float cellArea = m_fThickenMinDist * m_fThickenMinDist;
		int maxPoints = area / cellArea * m_fThickenDensity;
		if (maxPoints < 1)
			maxPoints = 1;

		int spawned = 0;
		int attempts = maxPoints * 3;

		for (int i = 0; i < attempts; i++)
		{
			if (spawned >= maxPoints)
				break;

			// Random point in circle (uniform distribution via sqrt)
			float angle = Math.RandomFloat(0, Math.PI * 2.0);
			float dist = Math.Sqrt(Math.RandomFloat(0, 1)) * m_fBrushRadius;
			float px = center[0] + Math.Cos(angle) * dist;
			float pz = center[2] + Math.Sin(angle) * dist;

			// Water check
			if (!TerrainUtils.IsAboveWater(m_World, px, pz))
				continue;

			// Min-distance check against existing world entities
			vector checkPos = Vector(px, m_World.GetSurfaceY(px, pz), pz);
			if (HasExistingEntity(checkPos, m_fThickenMinDist))
				continue;

			// Pick random prefab from collected list
			int prefabIdx = Math.RandomInt(0, prefabNames.Count());
			string prefab = prefabNames[prefabIdx];

			// Random yaw
			float yaw = Math.RandomFloat(0, 360);

			// Random scale
			float scale = TerrainUtils.GetRandomScale(m_fThickenScaleMin, m_fThickenScaleMax);

			// Compute spawn position with terrain height
			float terrainY = m_API.GetTerrainSurfaceY(px, pz);
			vector spawnPos = Vector(px, terrainY, pz);

			// Spawn entity (upright, not slope-aligned)
			IEntitySource src = TerrainUtils.SpawnEntity(m_API, prefab, spawnPos, yaw, scale, false);
			if (src)
			{
				m_aCreatedSources.Insert(src);
				spawned++;
			}
		}

		m_iStrokeModified += spawned;

	}

	//==============================================================================================
	// COLLISION DETECTION
	//==============================================================================================
	protected bool HasExistingEntity(vector pos, float radius)
	{
		if (!m_World)
			return false;

		m_bCollisionDetected = false;
		m_World.QueryEntitiesBySphere(pos, radius, OnCollisionQuery, null, EQueryEntitiesFlags.ALL);
		return m_bCollisionDetected;
	}

	// Callback for collision query - returns false to stop on first hit
	protected bool OnCollisionQuery(IEntity ent)
	{
		if (!ent)
			return true;

		// Skip terrain
		if (m_bSkipTerrain && ent.IsInherited(GenericTerrainEntity))
			return true;

		m_bCollisionDetected = true;
		return false;
	}

	//==============================================================================================
	// LOGGING
	//==============================================================================================
	protected void Log(string message)
	{
		TerrainUtils.Log("DensityPainter", message, m_iVerbosity);
	}

	//----------------------------------------------------------------------------------------------
	protected void LogVerbose(string message)
	{
		TerrainUtils.Log("DensityPainter", message, m_iVerbosity, 2);
	}
}

#endif // WORKBENCH
