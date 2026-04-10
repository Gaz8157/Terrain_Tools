//==================================================================================================
// EraserTool - Brush-Based Entity Deletion Tool
//==================================================================================================
// Dedicated eraser tool for removing entities from terrain with a visual brush.
// Supports filtering by name, layer, and entity type.
//
// Controls:
//   Left Click + Drag  = Erase entities in brush
//   Ctrl + Scroll       = Adjust brush radius
//   Ctrl + Z            = Undo
//==================================================================================================

#ifdef WORKBENCH

[WorkbenchToolAttribute(
	name: "Entity Eraser",
	description: "Brush-based entity deletion with filtering.\n" +
		"Left-click to erase, Ctrl+Scroll = radius.\n" +
		"Ctrl+Z to undo.",
	wbModules: { "WorldEditor" },
	awesomeFontCode: 0xF12D)]
class EraserTool : WorldEditorTool
{
	//==============================================================================================
	// CONSTANTS
	//==============================================================================================
	protected static const float RADIUS_MIN = 1.0;
	protected static const float RADIUS_MAX = 500.0;
	protected static const float RADIUS_STEP = 2.0;
	protected static const float ERASE_SPACING_RATIO = 0.4;
	protected static const int COLOR_ERASE = 0xFFFF3232;

	//==============================================================================================
	// BRUSH
	//==============================================================================================
	[Attribute("20", UIWidgets.Slider, desc: "Brush radius in meters (Ctrl+Scroll to adjust)", params: "1 500 1", category: "Brush")]
	protected float m_fBrushRadius;

	//==============================================================================================
	// FILTER
	//==============================================================================================
	[Attribute("0", UIWidgets.ComboBox, desc: "Which entities the brush can erase",
		enums: { ParamEnum("All Entities", "0"), ParamEnum("Name Contains", "1"), ParamEnum("Current Layer Only", "2") },
		category: "Filter")]
	protected int m_iFilterMode;

	[Attribute("", UIWidgets.EditBox, desc: "Only erase entities whose prefab name contains this text", category: "Filter")]
	protected string m_sNameFilter;

	[Attribute("true", UIWidgets.CheckBox, desc: "Never erase the terrain entity itself", category: "Filter")]
	protected bool m_bSkipTerrain;

	//==============================================================================================
	// SETTINGS
	//==============================================================================================
	[Attribute("200", UIWidgets.Slider, desc: "Maximum entities deleted per stroke. Caps large accidental deletions on big maps — keep low on 10x10+ worlds.", params: "10 2000 10", category: "Settings")]
	protected int m_iMaxPerStroke;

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
	protected vector m_vLastErasePos;
	protected int m_iStrokeDeleteCount;
	protected BaseWorld m_World;

	//==============================================================================================
	// TOOL LIFECYCLE
	//==============================================================================================
	override void OnActivate()
	{
		m_bMouseHeld = false;
		m_iStrokeDeleteCount = 0;
		m_bManageEditAction = false;

		if (m_API)
			m_World = m_API.GetWorld();

		Log("Entity Eraser activated. Left-click to erase, Ctrl+Scroll for radius.");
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

		// Get world position under cursor
		vector traceStart, traceEnd, traceDir;
		if (!m_API.TraceWorldPos(x, y, TraceFlags.WORLD, traceStart, traceEnd, traceDir))
			return;

		m_vLastMousePos = traceEnd;

		// Update brush preview circle
		UpdateBrushPreview(traceEnd);

		// Erase while dragging
		if (m_bMouseHeld)
		{
			float eraseSpacing = m_fBrushRadius * ERASE_SPACING_RATIO;
			if (vector.DistanceXZ(traceEnd, m_vLastErasePos) >= eraseSpacing)
			{
				EraseAtPosition(traceEnd);
				m_vLastErasePos = traceEnd;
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

		// Safety: end any stale edit action from a missed release
		if (m_bMouseHeld && m_bManageEditAction)
		{
			m_API.EndEntityAction();
			m_bManageEditAction = false;
		}

		m_bMouseHeld = true;
		m_vLastErasePos = traceEnd;
		m_iStrokeDeleteCount = 0;

		// Begin undo action — try to start our own action.
		// If one is already in progress, BeginEntityAction returns false safely.
		// We only call EndEntityAction if Begin returned true (we own it).
		m_bManageEditAction = m_API.BeginEntityAction("Entity Eraser Delete");

		// Erase at click position
		EraseAtPosition(traceEnd);
	}

	//----------------------------------------------------------------------------------------------
	override void OnMouseReleaseEvent(float x, float y, WETMouseButtonFlag buttons)
	{
		// Stop erasing on any release while active (don't require exact flag match)
		if (!m_bMouseHeld)
			return;

		m_bMouseHeld = false;

		// End undo action
		if (m_bManageEditAction)
		{
			m_API.EndEntityAction();
			m_bManageEditAction = false;
		}

		if (m_iStrokeDeleteCount > 0)
			Log(string.Format("Erased %1 entities.", m_iStrokeDeleteCount));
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
	// BRUSH PREVIEW
	//==============================================================================================
	protected void UpdateBrushPreview(vector pos)
	{
		// Clear old shape
		m_BrushShape = null;

		if (pos == vector.Zero)
			return;

		// Lift circle slightly above terrain to avoid z-fighting
		vector drawPos = pos;
		drawPos[1] = drawPos[1] + 0.3;

		// Red brush circle
		m_BrushShape = CreateCircle(drawPos, vector.Up, m_fBrushRadius, COLOR_ERASE, 50, ShapeFlags.NOZBUFFER);
	}

	//==============================================================================================
	// ERASE LOGIC
	//==============================================================================================
	protected void EraseAtPosition(vector center)
	{
		if (!m_World)
		{
			if (m_API)
				m_World = m_API.GetWorld();
			if (!m_World)
				return;
		}

		// Stop processing if stroke cap already reached
		if (m_iStrokeDeleteCount >= m_iMaxPerStroke)
			return;

		// Query entities in brush radius
		array<IEntity> entities = SCR_WorldEditorToolHelper.QueryEntitiesBySphere(m_World, center, m_fBrushRadius);
		if (!entities || entities.IsEmpty())
			return;

		int currentLayerId = m_API.GetCurrentEntityLayerId();

		// Prepare lowercase name filter once if needed
		string filterLower = m_sNameFilter;
		if (m_iFilterMode == 1)
			filterLower.ToLower();

		// --- Collect pass: build list of entity sources to delete ---
		array<IEntitySource> toDelete = {};

		foreach (IEntity ent : entities)
		{
			if (!ent)
				continue;

			// Respect per-stroke cap to prevent massive freezes on large maps
			if (m_iStrokeDeleteCount + toDelete.Count() >= m_iMaxPerStroke)
			{
				TerrainUtils.Log("EntityEraser", string.Format("Stroke cap (%1) reached — release and re-click to continue.", m_iMaxPerStroke), m_iVerbosity, 1, LogLevel.WARNING, true);
				break;
			}

			// Skip terrain entity if configured
			if (m_bSkipTerrain && ent.IsInherited(GenericTerrainEntity))
				continue;

			// Always skip the world entity — deleting it corrupts the world
			if (ent.IsInherited(GenericWorldEntity))
				continue;

			// Get entity source for filtering and deletion
			IEntitySource src = m_API.EntityToSource(ent);
			if (!src)
				continue;

			// Skip entities in locked layers (prevents corrupting read-only parent worlds)
			int entLayerId = src.GetLayerID();
			if (m_API.IsEntityLayerLockedHierarchy(src.GetSubScene(), entLayerId))
				continue;

			// Filter: Name Contains
			if (m_iFilterMode == 1)
			{
				if (m_sNameFilter.IsEmpty())
					continue;

				string resName = src.GetResourceName();
				string resNameLower = resName;
				resNameLower.ToLower();
				if (resNameLower.IndexOf(filterLower) == -1)
					continue;
			}

			// Filter: Current Layer Only
			if (m_iFilterMode == 2)
			{
				if (entLayerId != currentLayerId)
					continue;
			}

			toDelete.Insert(src);
		}

		// --- Delete pass: batch delete collected entities ---
		if (!toDelete.IsEmpty())
		{
			m_API.DeleteEntities(toDelete);
			m_iStrokeDeleteCount += toDelete.Count();
		}
	}

	//==============================================================================================
	// LOGGING HELPERS
	//==============================================================================================
	protected void Log(string message)
	{
		TerrainUtils.Log("EntityEraser", message, m_iVerbosity);
	}

	//----------------------------------------------------------------------------------------------
	protected void LogVerbose(string message)
	{
		TerrainUtils.Log("EntityEraser", message, m_iVerbosity, 2);
	}
}

#endif // WORKBENCH
