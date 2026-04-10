//==================================================================================================
// TerrainUtils - Shared Utility Library
//==================================================================================================
// Static helpers for terrain normal calculation, slope detection, area tests,
// weighted random selection, noise generation, entity spawning, and logging.
// Used by all terrain tools.
//==================================================================================================

#ifdef WORKBENCH

class TerrainUtils
{
	//==============================================================================================
	// TERRAIN ANALYSIS
	//==============================================================================================

	// Get terrain surface normal at a world position using 4-sample height method
	// sampleDist: distance between height samples (smaller = more accurate, default 0.5m)
	static vector GetTerrainNormal(WorldEditorAPI api, float x, float z, float sampleDist = 0.5)
	{
		float hC = api.GetTerrainSurfaceY(x, z);
		float hR = api.GetTerrainSurfaceY(x + sampleDist, z);
		float hL = api.GetTerrainSurfaceY(x - sampleDist, z);
		float hF = api.GetTerrainSurfaceY(x, z + sampleDist);
		float hB = api.GetTerrainSurfaceY(x, z - sampleDist);

		// Central differences for better accuracy
		float dhdx = (hR - hL) / (2.0 * sampleDist);
		float dhdz = (hF - hB) / (2.0 * sampleDist);

		// Normal = (-dh/dx, 1, -dh/dz) normalized
		vector normal = Vector(-dhdx, 1.0, -dhdz);
		normal.Normalize();
		return normal;
	}

	// Get slope angle in degrees at a world position (0 = flat, 90 = vertical)
	static float GetSlopeAtPoint(WorldEditorAPI api, float x, float z, float sampleDist = 0.5)
	{
		vector normal = GetTerrainNormal(api, x, z, sampleDist);
		// Y component of unit normal = cos(slope angle)
		float cosSlope = Math.Clamp(normal[1], -1.0, 1.0);
		return Math.Acos(cosSlope) * Math.RAD2DEG;
	}

	// Get terrain height at position (convenience wrapper)
	static float GetTerrainHeight(WorldEditorAPI api, float x, float z)
	{
		return api.GetTerrainSurfaceY(x, z);
	}

	//==============================================================================================
	// POSITION VALIDATION
	//==============================================================================================

	// Check if position is above water
	static bool IsAboveWater(BaseWorld world, float x, float z)
	{
		float landHeight = world.GetSurfaceY(x, z);
		float waterHeight = world.GetOceanHeight(x, z);
		return landHeight >= waterHeight;
	}

	// Full position validation (above water + within altitude + within slope range)
	static bool IsPositionValid(BaseWorld world, WorldEditorAPI api, vector pos,
		float slopeMin = 0, float slopeMax = 90, float altMin = -500, float altMax = 5000)
	{
		// Water check
		if (!IsAboveWater(world, pos[0], pos[2]))
			return false;

		// Altitude check
		float altitude = api.GetTerrainSurfaceY(pos[0], pos[2]);
		if (altitude < altMin || altitude > altMax)
			return false;

		// Slope check
		float slope = GetSlopeAtPoint(api, pos[0], pos[2]);
		if (slope < slopeMin || slope > slopeMax)
			return false;

		return true;
	}

	//==============================================================================================
	// AREA BOUNDARY TESTS
	//==============================================================================================

	// Check if point is inside a circle (XZ plane)
	static bool IsInsideCircle(vector point, vector center, float radius)
	{
		return vector.DistanceXZ(point, center) <= radius;
	}

	// Check if point is inside an axis-aligned rectangle (XZ plane)
	static bool IsInsideRect(vector point, vector center, float halfWidth, float halfLength)
	{
		float dx = Math.AbsFloat(point[0] - center[0]);
		float dz = Math.AbsFloat(point[2] - center[2]);
		return dx <= halfWidth && dz <= halfLength;
	}

	// Check if point is inside a rotated rectangle (XZ plane)
	static bool IsInsideRotatedRect(vector point, vector center, float halfWidth, float halfLength, float rotationDeg)
	{
		// Translate point to rectangle-local coordinates
		float dx = point[0] - center[0];
		float dz = point[2] - center[2];

		// Rotate point by negative rotation to align with rectangle axes
		float rad = -rotationDeg * Math.DEG2RAD;
		float cosR = Math.Cos(rad);
		float sinR = Math.Sin(rad);

		float localX = dx * cosR - dz * sinR;
		float localZ = dx * sinR + dz * cosR;

		return Math.AbsFloat(localX) <= halfWidth && Math.AbsFloat(localZ) <= halfLength;
	}

	//==============================================================================================
	// WEIGHTED RANDOM SELECTION
	//==============================================================================================

	// Returns index from array based on weights (higher weight = higher probability)
	// weights: array of positive float values (don't need to sum to 1)
	// Returns -1 if array is empty or all weights are 0
	static int WeightedRandom(array<float> weights)
	{
		if (!weights || weights.IsEmpty())
			return -1;

		float totalWeight = 0;
		foreach (float w : weights)
			totalWeight += w;

		if (totalWeight <= 0)
			return -1;

		float roll = Math.RandomFloat(0, totalWeight);
		float cumulative = 0;

		for (int i = 0; i < weights.Count(); i++)
		{
			cumulative += weights[i];
			if (roll <= cumulative)
				return i;
		}

		// Fallback (shouldn't happen, but floating point safety)
		return weights.Count() - 1;
	}

	//==============================================================================================
	// ROTATION HELPERS
	//==============================================================================================

	// Compute terrain-aligned rotation angles from a terrain normal and desired yaw
	// Returns Vector(pitch, yaw, roll) suitable for entity creation
	static vector GetTerrainAlignedAngles(vector terrainNormal, float yawDeg)
	{
		float yawRad = yawDeg * Math.DEG2RAD;

		// Desired forward direction on the XZ plane
		vector forward = Vector(Math.Sin(yawRad), 0, Math.Cos(yawRad));

		// Right = forward cross normal
		vector right = forward * terrainNormal;
		right.Normalize();

		// Corrected forward = normal cross right
		forward = terrainNormal * right;
		forward.Normalize();

		// Build rotation matrix [right, up, forward]
		vector mat[3];
		mat[0] = right;
		mat[1] = terrainNormal;
		mat[2] = forward;

		// Convert to Euler angles
		vector angles = Math3D.MatrixToAngles(mat);
		return angles;
	}

	//==============================================================================================
	// SPLINE INTERPOLATION (Catmull-Rom)
	//==============================================================================================

	// Catmull-Rom spline interpolation between P1 and P2 on the XZ plane
	// P0, P3 are neighboring control points; t is 0-1 parameter
	// Returns interpolated position with Y=0 (caller sets terrain height)
	static vector CatmullRom(vector p0, vector p1, vector p2, vector p3, float t)
	{
		float t2 = t * t;
		float t3 = t2 * t;

		float x = 0.5 * ((2.0 * p1[0]) +
			(-p0[0] + p2[0]) * t +
			(2.0 * p0[0] - 5.0 * p1[0] + 4.0 * p2[0] - p3[0]) * t2 +
			(-p0[0] + 3.0 * p1[0] - 3.0 * p2[0] + p3[0]) * t3);

		float z = 0.5 * ((2.0 * p1[2]) +
			(-p0[2] + p2[2]) * t +
			(2.0 * p0[2] - 5.0 * p1[2] + 4.0 * p2[2] - p3[2]) * t2 +
			(-p0[2] + 3.0 * p1[2] - 3.0 * p2[2] + p3[2]) * t3);

		return Vector(x, 0, z);
	}

	// Get the tangent (derivative) of a Catmull-Rom spline at parameter t
	// Returns a direction vector on the XZ plane (not normalized)
	static vector CatmullRomTangent(vector p0, vector p1, vector p2, vector p3, float t)
	{
		float t2 = t * t;

		float dx = 0.5 * ((-p0[0] + p2[0]) +
			(4.0 * p0[0] - 10.0 * p1[0] + 8.0 * p2[0] - 2.0 * p3[0]) * t +
			(-3.0 * p0[0] + 9.0 * p1[0] - 9.0 * p2[0] + 3.0 * p3[0]) * t2);

		float dz = 0.5 * ((-p0[2] + p2[2]) +
			(4.0 * p0[2] - 10.0 * p1[2] + 8.0 * p2[2] - 2.0 * p3[2]) * t +
			(-3.0 * p0[2] + 9.0 * p1[2] - 9.0 * p2[2] + 3.0 * p3[2]) * t2);

		return Vector(dx, 0, dz);
	}

	// Estimate the arc length of a Catmull-Rom segment by summing linear sub-segments
	// steps: number of subdivisions for length estimation (higher = more accurate)
	static float CatmullRomSegmentLength(vector p0, vector p1, vector p2, vector p3, int steps = 16)
	{
		float length = 0;
		vector prev = p1; // t=0 evaluates to p1

		for (int i = 1; i <= steps; i++)
		{
			float t = i / (steps * 1.0);
			vector cur = CatmullRom(p0, p1, p2, p3, t);
			length += vector.DistanceXZ(prev, cur);
			prev = cur;
		}

		return length;
	}

	//==============================================================================================
	// NOISE GENERATION (Perlin-like)
	//==============================================================================================

	// Simple 2D value noise using hash-based pseudorandom
	// Useful for density variation, jitter, and procedural effects
	static float ValueNoise2D(float x, float y, int seed = 0)
	{
		int ix = Math.Floor(x);
		int iy = Math.Floor(y);
		float fx = x - ix;
		float fy = y - iy;

		// Smoothstep interpolation
		float u = fx * fx * (3.0 - 2.0 * fx);
		float v = fy * fy * (3.0 - 2.0 * fy);

		// Hash corners
		float n00 = HashFloat(ix, iy, seed);
		float n10 = HashFloat(ix + 1, iy, seed);
		float n01 = HashFloat(ix, iy + 1, seed);
		float n11 = HashFloat(ix + 1, iy + 1, seed);

		// Bilinear interpolation
		float nx0 = n00 + u * (n10 - n00);
		float nx1 = n01 + u * (n11 - n01);
		return nx0 + v * (nx1 - nx0);
	}

	// Fractal Brownian Motion for multi-octave noise
	// Returns value roughly in range [-1, 1] depending on octaves
	static float FBM(float x, float y, int octaves = 4, float lacunarity = 2.0, float gain = 0.5, int seed = 0)
	{
		float sum = 0;
		float amplitude = 1.0;
		float frequency = 1.0;
		float maxAmplitude = 0;

		for (int i = 0; i < octaves; i++)
		{
			sum += amplitude * (ValueNoise2D(x * frequency, y * frequency, seed + i) * 2.0 - 1.0);
			maxAmplitude += amplitude;
			frequency *= lacunarity;
			amplitude *= gain;
		}

		return sum / maxAmplitude; // Normalize to [-1, 1]
	}

	// Integer hash to float [0, 1)
	protected static float HashFloat(int x, int y, int seed)
	{
		int h = seed;
		h = h ^ (x * 374761393);
		h = h ^ (y * 668265263);
		h = h ^ (h >> 13);
		h = h * 1274126177;
		h = h ^ (h >> 16);

		// Convert to [0, 1)
		if (h < 0) h = -h;
		return (h - (h / 10000) * 10000) / 10000.0;
	}

	//==============================================================================================
	// ENTITY SPAWNING
	//==============================================================================================

	// Shared entity creation used by all terrain tools.
	// spawnPos: final world position (caller computes Y including any height offset)
	// yawDeg: desired yaw rotation in degrees
	// scale: uniform scale (1.0 = default)
	// alignToSlope: if true, pitch/roll are computed from terrain normal at spawnPos
	// Returns the IEntitySource on success, null on failure.
	static IEntitySource SpawnEntity(WorldEditorAPI api, string resourcePath,
		vector spawnPos, float yawDeg, float scale, bool alignToSlope)
	{
		int layerId = api.GetCurrentEntityLayerId();

		// Create entity (not CreateEntityExt — avoids unwanted terrain alignment)
		IEntitySource src = api.CreateEntity(resourcePath, "", layerId, null, spawnPos, vector.Zero);

		if (!src)
			return null;

		// Handle RELATIVE_Y flag — entity uses offset from terrain, not absolute Y
		vector point = Vector(spawnPos[0], spawnPos[1], spawnPos[2]);
		int flags;
		if (src.Get("Flags", flags))
		{
			if (flags & EntityFlags.RELATIVE_Y)
			{
				// For RELATIVE_Y entities, store just the offset above terrain
				float terrainY = api.GetTerrainSurfaceY(spawnPos[0], spawnPos[2]);
				point[1] = spawnPos[1] - terrainY;
			}
		}

		// Set coords explicitly
		api.SetVariableValue(src, null, "coords", string.Format("%1 %2 %3", point[0], point[1], point[2]));

		// Compute angles
		vector angles = vector.Zero;
		if (alignToSlope)
		{
			vector normal = GetTerrainNormal(api, spawnPos[0], spawnPos[2]);
			angles = GetTerrainAlignedAngles(normal, yawDeg);
		}
		else
		{
			angles[0] = yawDeg;
		}

		// Always write angles to override any default orientation
		// Format: pitch, yaw, roll for SetVariableValue
		api.SetVariableValue(src, null, "angles", string.Format("%1 %2 %3", angles[1], angles[0], angles[2]));

		// Set scale (skip if default to keep entity source clean)
		if (scale != 1)
			api.SetVariableValue(src, null, "scale", scale.ToString());

		return src;
	}

	//==============================================================================================
	// SCALE HELPERS
	//==============================================================================================

	// Get a random scale within range. Handles min > max (swaps) and min == max (no random call).
	// Safe against Math.RandomFloat crash when min == max.
	static float GetRandomScale(float scaleMin, float scaleMax)
	{
		float sMin = scaleMin;
		float sMax = scaleMax;
		if (sMin > sMax)
		{
			float temp = sMin;
			sMin = sMax;
			sMax = temp;
		}
		if (sMin == sMax)
			return sMin;
		return Math.RandomFloat(sMin, sMax);
	}

	//==============================================================================================
	// LOGGING
	//==============================================================================================

	// Unified logging for all terrain tools.
	// prefix: tool name (e.g. "AutoDecorator", "BiomePainter")
	// message: the log message
	// verbosity: the tool's current verbosity setting (0=Silent, 1=Normal, 2=Verbose)
	// minVerbosity: minimum verbosity level required to show this message (default 1)
	// level: Enforce LogLevel for Print() (NORMAL, WARNING, ERROR, VERBOSE)
	// forceShow: if true, always show regardless of verbosity
	static void Log(string prefix, string message, int verbosity,
		int minVerbosity = 1, LogLevel level = LogLevel.NORMAL, bool forceShow = false)
	{
		// Errors and forced messages always show
		if (level == LogLevel.ERROR || forceShow)
		{
			Print(string.Format("[%1] %2", prefix, message), level);
			return;
		}

		// Check verbosity threshold
		if (verbosity < minVerbosity)
			return;

		Print(string.Format("[%1] %2", prefix, message), level);
	}

	//==============================================================================================
	// BOUNDING BOX FROM SELECTION
	//==============================================================================================

	// Get axis-aligned bounding box from currently selected entities
	// Returns true if valid selection exists, false otherwise
	static bool GetSelectionBounds(WorldEditorAPI api, out vector mins, out vector maxs)
	{
		int count = api.GetSelectedEntitiesCount();
		if (count == 0)
			return false;

		mins = Vector(float.MAX, float.MAX, float.MAX);
		maxs = Vector(-float.MAX, -float.MAX, -float.MAX);

		for (int i = 0; i < count; i++)
		{
			IEntity ent = api.SourceToEntity(api.GetSelectedEntity(i));
			if (!ent) continue;

			vector pos = ent.GetOrigin();

			if (pos[0] < mins[0]) mins[0] = pos[0];
			if (pos[1] < mins[1]) mins[1] = pos[1];
			if (pos[2] < mins[2]) mins[2] = pos[2];

			if (pos[0] > maxs[0]) maxs[0] = pos[0];
			if (pos[1] > maxs[1]) maxs[1] = pos[1];
			if (pos[2] > maxs[2]) maxs[2] = pos[2];
		}

		return true;
	}
}

#endif
