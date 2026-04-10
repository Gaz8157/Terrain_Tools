//==================================================================================================
// AutoDecoratorPreset - Extended Configuration Storage
//==================================================================================================
// Stores user-defined presets for the AutoDecorator plugin.
// Now supports all Phase 1 settings: palette entries, area mode, slope/altitude
// filtering, density falloff, and batch size.
// Uses key=value file format for robust serialization.
//==================================================================================================

#ifdef WORKBENCH

class AutoDecoratorPreset
{
	// Identification
	string Name;

	// Palette entries (prefab + weight + per-item settings)
	ref array<ref AutoDecoratorPresetPaletteEntry> PaletteEntries;

	// Spatial
	float Radius;
	float MinDistance;
	int AreaMode;       // 0=Circle, 1=Rectangle, 2=SelectionBox
	float RectWidth;
	float RectLength;

	// Filtering
	float SlopeMin;
	float SlopeMax;
	float AltitudeMin;
	float AltitudeMax;

	// Objects
	float ScaleMin;
	float ScaleMax;
	float HeightOffset;
	bool AutoAdjustHeight;
	bool GroundSnap;

	// Density
	int FalloffMode;    // 0=Uniform, 1=CenterDense, 2=EdgeDense, 3=Gaussian

	// Generation
	int MaxCount;
	int BatchSize;

	//----------------------------------------------------------------------------------------------
	void AutoDecoratorPreset()
	{
		PaletteEntries = new array<ref AutoDecoratorPresetPaletteEntry>();
		Radius = 50.0;
		MinDistance = 5.0;
		AreaMode = 0;
		RectWidth = 100;
		RectLength = 100;
		SlopeMin = 0;
		SlopeMax = 90;
		AltitudeMin = -500;
		AltitudeMax = 5000;
		ScaleMin = 0.8;
		ScaleMax = 1.2;
		HeightOffset = -1.0;
		AutoAdjustHeight = true;
		GroundSnap = true;
		FalloffMode = 0;
		MaxCount = -1;
		BatchSize = 0;
	}

	//----------------------------------------------------------------------------------------------
	// Write preset to file using key=value format
	//----------------------------------------------------------------------------------------------
	void WriteToFile(FileHandle file)
	{
		file.WriteLine("[Preset]");
		file.WriteLine("Name=" + Name);
		file.WriteLine(string.Format("Radius=%1", Radius));
		file.WriteLine(string.Format("MinDistance=%1", MinDistance));
		file.WriteLine(string.Format("AreaMode=%1", AreaMode));
		file.WriteLine(string.Format("RectWidth=%1", RectWidth));
		file.WriteLine(string.Format("RectLength=%1", RectLength));
		file.WriteLine(string.Format("SlopeMin=%1", SlopeMin));
		file.WriteLine(string.Format("SlopeMax=%1", SlopeMax));
		file.WriteLine(string.Format("AltitudeMin=%1", AltitudeMin));
		file.WriteLine(string.Format("AltitudeMax=%1", AltitudeMax));
		file.WriteLine(string.Format("ScaleMin=%1", ScaleMin));
		file.WriteLine(string.Format("ScaleMax=%1", ScaleMax));
		file.WriteLine(string.Format("HeightOffset=%1", HeightOffset));
		file.WriteLine(string.Format("AutoAdjustHeight=%1", AutoAdjustHeight));
		file.WriteLine(string.Format("GroundSnap=%1", GroundSnap));
		file.WriteLine(string.Format("FalloffMode=%1", FalloffMode));
		file.WriteLine(string.Format("MaxCount=%1", MaxCount));
		file.WriteLine(string.Format("BatchSize=%1", BatchSize));
		file.WriteLine(string.Format("PaletteCount=%1", PaletteEntries.Count()));

		foreach (AutoDecoratorPresetPaletteEntry entry : PaletteEntries)
		{
			file.WriteLine("[PaletteEntry]");
			file.WriteLine("Prefab=" + entry.Prefab);
			file.WriteLine(string.Format("Weight=%1", entry.Weight));
			file.WriteLine(string.Format("ScaleMin=%1", entry.ScaleMin));
			file.WriteLine(string.Format("ScaleMax=%1", entry.ScaleMax));
			file.WriteLine(string.Format("MinDistOverride=%1", entry.MinDistOverride));
			file.WriteLine(string.Format("HeightOffset=%1", entry.HeightOffset));
			file.WriteLine(string.Format("AlignToSlope=%1", entry.AlignToSlope));
			file.WriteLine(string.Format("SlopeMin=%1", entry.SlopeMin));
			file.WriteLine(string.Format("SlopeMax=%1", entry.SlopeMax));
		}

		file.WriteLine("[EndPreset]");
	}

	//----------------------------------------------------------------------------------------------
	// Read preset from file. Returns true if a preset was successfully read.
	//----------------------------------------------------------------------------------------------
	bool ReadFromFile(FileHandle file)
	{
		string line;

		// Find [Preset] header
		while (file.ReadLine(line) > 0)
		{
			line = line.Trim();
			if (line == "[Preset]")
				break;
			if (line == "")
				continue;
			// If we hit something unexpected, stop
			return false;
		}

		AutoDecoratorPresetPaletteEntry currentEntry = null;

		// Read key=value pairs — all line reading driven here
		while (file.ReadLine(line) > 0)
		{
			line = line.Trim();

			if (line == "[EndPreset]")
			{
				if (currentEntry && currentEntry.IsValid())
					PaletteEntries.Insert(currentEntry);
				return true;
			}

			if (line == "[PaletteEntry]")
			{
				if (currentEntry && currentEntry.IsValid())
					PaletteEntries.Insert(currentEntry);
				currentEntry = new AutoDecoratorPresetPaletteEntry();
				continue;
			}

			if (line == "" || line.IndexOf("=") < 0)
				continue;

			if (currentEntry)
				currentEntry.ParseKeyValue(line);
			else
				ParseKeyValue(line);
		}

		if (currentEntry && currentEntry.IsValid())
			PaletteEntries.Insert(currentEntry);

		return Name != "";
	}

	//----------------------------------------------------------------------------------------------
	void ParseKeyValue(string line)
	{
		int eqIdx = line.IndexOf("=");
		if (eqIdx < 0) return;

		string key = line.Substring(0, eqIdx);
		string value = line.Substring(eqIdx + 1, line.Length() - eqIdx - 1);

		if (key == "Name") Name = value;
		else if (key == "Radius") Radius = value.ToFloat();
		else if (key == "MinDistance") MinDistance = value.ToFloat();
		else if (key == "AreaMode") AreaMode = value.ToInt();
		else if (key == "RectWidth") RectWidth = value.ToFloat();
		else if (key == "RectLength") RectLength = value.ToFloat();
		else if (key == "SlopeMin") SlopeMin = value.ToFloat();
		else if (key == "SlopeMax") SlopeMax = value.ToFloat();
		else if (key == "AltitudeMin") AltitudeMin = value.ToFloat();
		else if (key == "AltitudeMax") AltitudeMax = value.ToFloat();
		else if (key == "ScaleMin") ScaleMin = value.ToFloat();
		else if (key == "ScaleMax") ScaleMax = value.ToFloat();
		else if (key == "HeightOffset") HeightOffset = value.ToFloat();
		else if (key == "AutoAdjustHeight") AutoAdjustHeight = value.ToInt() != 0;
		else if (key == "GroundSnap") GroundSnap = value.ToInt() != 0;
		else if (key == "FalloffMode") FalloffMode = value.ToInt();
		else if (key == "MaxCount") MaxCount = value.ToInt();
		else if (key == "BatchSize") BatchSize = value.ToInt();
		// PaletteCount is informational only, not needed for parsing
	}
}

//==================================================================================================
// Lightweight palette entry for preset serialization (no Attribute decorators)
//==================================================================================================
class AutoDecoratorPresetPaletteEntry
{
	string Prefab;
	float Weight;
	float ScaleMin;
	float ScaleMax;
	float MinDistOverride;
	float HeightOffset;
	bool AlignToSlope;
	float SlopeMin;
	float SlopeMax;

	void AutoDecoratorPresetPaletteEntry()
	{
		Prefab = "";
		Weight = 1.0;
		ScaleMin = 0.8;
		ScaleMax = 1.2;
		MinDistOverride = -1;
		HeightOffset = 0;
		AlignToSlope = false;
		SlopeMin = 0;
		SlopeMax = 90;
	}

	// Parse a single key=value line for this entry (caller drives line reading)
	void ParseKeyValue(string line)
	{
		int eqIdx = line.IndexOf("=");
		if (eqIdx < 0) return;

		string key = line.Substring(0, eqIdx);
		string value = line.Substring(eqIdx + 1, line.Length() - eqIdx - 1);

		if (key == "Prefab") Prefab = value;
		else if (key == "Weight") Weight = value.ToFloat();
		else if (key == "ScaleMin") ScaleMin = value.ToFloat();
		else if (key == "ScaleMax") ScaleMax = value.ToFloat();
		else if (key == "MinDistOverride") MinDistOverride = value.ToFloat();
		else if (key == "HeightOffset") HeightOffset = value.ToFloat();
		else if (key == "AlignToSlope") AlignToSlope = value.ToInt() != 0;
		else if (key == "SlopeMin") SlopeMin = value.ToFloat();
		else if (key == "SlopeMax") SlopeMax = value.ToFloat();
	}

	bool IsValid()
	{
		return Prefab != "";
	}
}

#endif
