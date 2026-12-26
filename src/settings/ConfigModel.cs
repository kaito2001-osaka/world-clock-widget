using System.IO;
using System.Text.Json;
using System.Text.Json.Serialization;

namespace WorldClockSettings;

// Mirrors the config.json schema consumed by the C++ gadget. The settings app
// OWNS config.json; it never touches state.json (owned by the gadget).
public sealed class CityModel
{
    [JsonPropertyName("label")] public string Label { get; set; } = "";
    [JsonPropertyName("tz")]    public string Tz { get; set; } = "";

    [JsonIgnore] public string Display => string.IsNullOrWhiteSpace(Label) ? Tz : $"{Label}  ({Tz})";

    // The gadget shows --:-- for a zone it cannot resolve; the city list flags
    // such entries (e.g. hand-edited into config.json) so the user can see why.
    [JsonIgnore] public bool HasUnknownTz => !TimeZoneIds.IsValid(Tz);
}

public enum ConfigLoadStatus
{
    Ok,          // parsed from config.json
    Missing,     // no file yet
    Unreadable,  // exists but could not be read (locked, access denied)
    TooLarge,    // larger than ConfigModel.MaxFileBytes; not read
    Invalid,     // read, but not a config this app can parse
}

// What a save does with the config.json it reads back just before writing.
public enum SaveAction
{
    Merge,      // the file reads cleanly: keep its value for fields not edited
    Overwrite,  // write the window's settings as they are
    Abort,      // write nothing: the file may hold edits the window never saw
}

[Flags]
internal enum ConfigFields
{
    None = 0,
    Cities = 1 << 0,
    DisplayMode = 1 << 1,
    Layout = 1 << 2,
    HourFormat = 1 << 3,
    ShowDate = 1 << 4,
    DateFormat = 1 << 5,
    ShowSeconds = 1 << 6,
    Size = 1 << 7,
    Opacity = 1 << 8,
    AlwaysOnTop = 1 << 9,
    LockPosition = 1 << 10,
    LaunchAtStartup = 1 << 11,
    Theme = 1 << 12,
}

public sealed class ConfigModel
{
    [JsonPropertyName("cities")]       public List<CityModel> Cities { get; set; } = new();
    [JsonPropertyName("displayMode")]  public string DisplayMode { get; set; } = "digital"; // digital|analog
    [JsonPropertyName("layout")]       public string Layout { get; set; } = "vertical";     // vertical|horizontal
    [JsonPropertyName("hourFormat")]   public int HourFormat { get; set; } = 24;            // 12|24
    [JsonPropertyName("showDate")]     public bool ShowDate { get; set; } = true;
    [JsonPropertyName("dateFormat")]   public string DateFormat { get; set; } = "ddd, MMM d";
    [JsonPropertyName("showSeconds")]  public bool ShowSeconds { get; set; } = false;
    [JsonPropertyName("size")]         public string Size { get; set; } = "medium";         // small|medium|large
    [JsonPropertyName("opacity")]      public int Opacity { get; set; } = 85;               // 0..100
    [JsonPropertyName("alwaysOnTop")]  public bool AlwaysOnTop { get; set; } = false;
    [JsonPropertyName("lockPosition")] public bool LockPosition { get; set; } = false;
    [JsonPropertyName("launchAtStartup")] public bool LaunchAtStartup { get; set; } = false;
    [JsonPropertyName("theme")]        public string Theme { get; set; } = "dark";

    // The gadget's limits (kMaxLabelChars and friends in Config.hpp): it sizes
    // its panel from the longest strings of every city, so nothing longer or
    // more may reach it (#54). File parsing counts code points like the gadget;
    // the editor's UTF-16 limit is conservatively no larger.
    public const int MaxLabelLength = 64;
    public const int MaxDateFormatLength = 64;
    public const int MaxCities = 32;

    // The gadget's kMaxConfigFileBytes, in bytes on disk: both apps refuse the
    // same files, and say it is the size (#87).
    public const long MaxFileBytes = 1 << 20;

    [JsonIgnore] public List<string> CorrectedFields { get; } = new();

    private static readonly JsonSerializerOptions Opts = new()
    {
        WriteIndented = true,
        DefaultIgnoreCondition = JsonIgnoreCondition.Never,
    };

    public static string ConfigDir
    {
        get
        {
            var dir = Path.Combine(
                Environment.GetFolderPath(Environment.SpecialFolder.ApplicationData),
                "WorldClockGadget");
            Directory.CreateDirectory(dir);
            return dir;
        }
    }

    public static string ConfigPath => Path.Combine(ConfigDir, "config.json");

    public static ConfigModel Default()
    {
        return new ConfigModel
        {
            Cities = new List<CityModel>
            {
                new() { Label = "Tokyo",    Tz = "Asia/Tokyo" },
                new() { Label = "Portland", Tz = "America/Los_Angeles" },
                new() { Label = "London",   Tz = "Europe/London" },
                new() { Label = "New York", Tz = "America/New_York" },
            }
        };
    }

    // Anything other than Ok comes back with the defaults, and the status says
    // so: the caller must not save those over a file that still holds the
    // user's settings without telling them first.
    public static ConfigModel Load(out ConfigLoadStatus status) => LoadFile(ConfigPath, out status);

    // Load's steps on any path, so tests never touch the user's config.json.
    // The StreamReader decodes a UTF-8, UTF-16 or UTF-32 BOM; the gadget's
    // DecodeConfigBytes follows it.
    internal static ConfigModel LoadFile(string path, out ConfigLoadStatus status)
    {
        string json;
        try
        {
            // Missing only when the open itself says not found: File.Exists is
            // also false for a file it cannot access, and a save treats a
            // missing file as safe to write (#102).
            // One open for the size check and the read, as the gadget does: a
            // replace between two opens could hand us a file that was never
            // checked. The reader decodes like File.ReadAllText (UTF-8 unless
            // a BOM says otherwise).
            using var stream = new FileStream(path, FileMode.Open, FileAccess.Read, FileShare.Read);
            if (stream.Length > MaxFileBytes)
            {
                status = ConfigLoadStatus.TooLarge;
                return Default();
            }
            using var reader = new StreamReader(stream, System.Text.Encoding.UTF8,
                                                detectEncodingFromByteOrderMarks: true);
            json = reader.ReadToEnd();
        }
        catch (Exception e) when (e is FileNotFoundException or DirectoryNotFoundException)
        {
            status = ConfigLoadStatus.Missing;
            return Default();
        }
        catch
        {
            status = ConfigLoadStatus.Unreadable;
            return Default();
        }

        var model = Parse(json);
        if (model != null)
        {
            status = ConfigLoadStatus.Ok;
            return model;
        }
        status = ConfigLoadStatus.Invalid;
        return Default();
    }

    // Match ParseConfig in the gadget: a bad field must not discard good cities.
    // Kept apart from Load so tests never touch the user's config.json.
    internal static ConfigModel? Parse(string json)
    {
        try
        {
            using var document = JsonDocument.Parse(json);
            var root = document.RootElement;
            if (root.ValueKind != JsonValueKind.Object) return null;
            var model = Default();
            var reader = new ConfigReader(model.CorrectedFields);
            var cities = reader.Find(root, "cities");
            if (cities.ValueKind == JsonValueKind.Array)
            {
                var list = new List<CityModel>();
                int index = 0;
                foreach (var city in cities.EnumerateArray())
                {
                    if (list.Count == MaxCities) break;
                    string path = $"cities[{index++}]";
                    if (city.ValueKind != JsonValueKind.Object)
                    {
                        reader.Correct(path);
                        continue;
                    }
                    string label = reader.String(city, "label", "", path + ".");
                    string tz = reader.String(city, "tz", "", path + ".");
                    if (tz.Length == 0) { reader.Correct(path + ".tz"); continue; }
                    list.Add(new CityModel { Label = Truncate(label, MaxLabelLength), Tz = tz });
                }
                if (list.Count != 0) model.Cities = list;
            }
            else if (cities.ValueKind != JsonValueKind.Undefined) reader.Correct("cities");

            string mode = reader.String(root, "displayMode", "digital");
            model.DisplayMode = mode == "analog" ? "analog" : "digital";
            string layout = reader.String(root, "layout", "vertical");
            model.Layout = layout == "horizontal" ? "horizontal" : "vertical";
            model.HourFormat = reader.Int(root, "hourFormat", 24) == 12 ? 12 : 24;
            model.ShowDate = reader.Bool(root, "showDate", true);
            string date = reader.String(root, "dateFormat", "ddd, MMM d");
            model.DateFormat = Truncate(date.Length == 0 ? "ddd, MMM d" : date, MaxDateFormatLength);
            model.ShowSeconds = reader.Bool(root, "showSeconds", false);
            string size = reader.String(root, "size", "medium");
            model.Size = size is "small" or "large" ? size : "medium";
            model.Opacity = Math.Clamp(reader.Int(root, "opacity", 85), 10, 100);
            model.AlwaysOnTop = reader.Bool(root, "alwaysOnTop", false);
            model.LockPosition = reader.Bool(root, "lockPosition", false);
            model.LaunchAtStartup = reader.Bool(root, "launchAtStartup", false);
            model.Theme = reader.String(root, "theme", "dark");
            return model;
        }
        catch (JsonException)
        {
            return null;
        }
        catch (InvalidOperationException)
        {
            // String values with an unpaired surrogate escape are decoded by
            // ConfigReader.String; this only guards anything else that would
            // ask System.Text.Json to decode one.
            return null;
        }
    }

    private sealed class ConfigReader(List<string> corrected)
    {
        public void Correct(string path)
        {
            if (!corrected.Contains(path)) corrected.Add(path);
        }

        // TryGetProperty chooses the last duplicate; the gadget chooses the first.
        public JsonElement Find(JsonElement parent, string key)
        {
            foreach (var property in parent.EnumerateObject())
                if (NameIs(property, key)) return property.Value;
            return default;
        }

        // NameEquals throws on a name with an unpaired surrogate escape. Such a
        // name is never one of ours (the gadget reads it with U+FFFD), so it is
        // an unknown key and is skipped, not a reason to reject the file (#87).
        private static bool NameIs(JsonProperty property, string key)
        {
            try { return property.NameEquals(key); }
            catch (InvalidOperationException) { return false; }
        }

        public string String(JsonElement parent, string key, string fallback, string prefix = "")
        {
            var value = Find(parent, key);
            if (value.ValueKind == JsonValueKind.String) return Decode(value);
            if (value.ValueKind != JsonValueKind.Undefined) Correct(prefix + key);
            return fallback;
        }

        // GetString throws on an unpaired surrogate escape ("\ud83d"), which
        // used to reject the whole file. The gadget shows U+FFFD in its place
        // (#6), so decode it the same way (#87). Not a correction: like a
        // truncated label, both apps show the same value without a warning.
        private static string Decode(JsonElement value)
        {
            try { return value.GetString()!; }
            catch (InvalidOperationException) { return UnescapeLenient(value.GetRawText()); }
        }

        public bool Bool(JsonElement parent, string key, bool fallback)
        {
            var value = Find(parent, key);
            if (value.ValueKind is JsonValueKind.True or JsonValueKind.False) return value.GetBoolean();
            if (value.ValueKind != JsonValueKind.Undefined) Correct(key);
            return fallback;
        }

        public int Int(JsonElement parent, string key, int fallback)
        {
            var value = Find(parent, key);
            // Use the gadget's double conversion and truncation bounds, including
            // fractions just below INT_MIN that still truncate into range.
            if (value.ValueKind == JsonValueKind.Number && value.TryGetDouble(out double number)
                && number > -2147483649.0 && number < 2147483648.0)
                return (int)number;
            if (value.ValueKind != JsonValueKind.Undefined) Correct(key);
            return fallback;
        }
    }

    // A JSON string token (quotes included, already validated by JsonDocument)
    // decoded like the gadget's parseString: a high surrogate pairs only with
    // a low surrogate right after it, and every unpaired one becomes U+FFFD.
    internal static string UnescapeLenient(string raw)
    {
        var units = new System.Text.StringBuilder(raw.Length);
        for (int i = 1; i < raw.Length - 1; i++)
        {
            char c = raw[i];
            if (c != '\\') { units.Append(c); continue; }
            char e = raw[++i];
            switch (e)
            {
                case 'b': units.Append('\b'); break;
                case 'f': units.Append('\f'); break;
                case 'n': units.Append('\n'); break;
                case 'r': units.Append('\r'); break;
                case 't': units.Append('\t'); break;
                case 'u':
                    units.Append((char)Convert.ToUInt16(raw.Substring(i + 1, 4), 16));
                    i += 4;
                    break;
                default: units.Append(e); break;   // " \ /
            }
        }
        var s = units.ToString();
        var result = new System.Text.StringBuilder(s.Length);
        for (int i = 0; i < s.Length; i++)
        {
            if (char.IsSurrogatePair(s, i)) { result.Append(s, i, 2); i++; }
            else if (char.IsSurrogate(s[i])) result.Append('�');
            else result.Append(s[i]);
        }
        return result.ToString();
    }

    // Match TruncateUtf8's code-point limit without splitting a surrogate pair.
    private static string Truncate(string s, int max)
    {
        int end = 0, count = 0;
        while (end < s.Length && count++ < max)
            end += char.IsSurrogatePair(s, end) ? 2 : 1;
        return s[..end];
    }

    public static string BackupPath => ConfigPath + ".bak";

    // Keeps a copy of a config.json that could not be loaded before it is
    // overwritten, so a hand edit with a typo is never simply lost.
    public static void BackUpExistingFile() => BackUpFile(ConfigPath, BackupPath);

    // Only "not found" from the copy itself means there is nothing to keep:
    // File.Exists is also false for a file that cannot be accessed, and the
    // save that follows could then replace it with no backup (#102 review).
    // Any other failure throws, and the caller skips the save.
    internal static void BackUpFile(string path, string backupPath)
    {
        try
        {
            File.Copy(path, backupPath, overwrite: true);
        }
        catch (Exception e) when (e is FileNotFoundException or DirectoryNotFoundException)
        {
        }
    }

    // The gadget writes config.json too (menu toggles). A replace can collide
    // with its replace or with a reader that has the file open; those clear
    // within milliseconds, so a few short retries ride them out.
    private const int ReplaceAttempts = 5;
    private const int ReplaceRetryMs = 50;

    // Atomic write: write to a temp file then replace, so the gadget's file
    // watcher never observes a half-written config. The temp name is ours
    // alone; the gadget replaces through "config.json.gadget.tmp".
    // Returns false, writing nothing, when the file would be larger than
    // MaxFileBytes: both apps refuse such a file on the next load, and the
    // serializer can get there from a smaller file (every non-ASCII character
    // in a long string becomes a 6-byte \uXXXX escape) (#101).
    public bool Save() => SaveTo(ConfigPath);

    // Whether Save would write this config, so a caller can find out before
    // doing anything else for the save (the backup before it).
    public bool FitsInFile() => ToFileBytes().Length <= MaxFileBytes;

    private byte[] ToFileBytes() => JsonSerializer.SerializeToUtf8Bytes(this, Opts);

    public bool SaveTo(string path)
    {
        var json = ToFileBytes();
        if (json.Length > MaxFileBytes) return false;
        var tmp = path + ".settings.tmp";
        // Flush to disk before the replace: otherwise a crash or power cut can
        // commit the rename while the data is still cached, leaving
        // config.json empty or zero-filled.
        try
        {
            using var fs = new FileStream(tmp, FileMode.Create, FileAccess.Write, FileShare.None);
            fs.Write(json);
            fs.Flush(flushToDisk: true);
        }
        catch
        {
            try { File.Delete(tmp); } catch { }
            throw;
        }
        for (int attempt = 1; ; attempt++)
        {
            try
            {
                if (File.Exists(path)) File.Replace(tmp, path, null);
                else File.Move(tmp, path);
                return true;
            }
            catch (Exception ex) when (ex is IOException or UnauthorizedAccessException
                                       && attempt < ReplaceAttempts)
            {
                Thread.Sleep(ReplaceRetryMs);
            }
            catch
            {
                try { File.Delete(tmp); } catch { }
                throw;
            }
        }
    }

    // Three-way merge for a save. `baseline` is what the window last loaded or
    // saved, `edited` is what it shows now, `disk` is config.json as it is now.
    // A field the user did not change in the window takes the file's value, so
    // a change made elsewhere since (the gadget's menu toggles) is not reverted.
    public static ConfigModel Merge(ConfigModel baseline, ConfigModel edited, ConfigModel disk) =>
        disk.WithFieldsFrom(edited, edited.ChangesFrom(baseline));

    internal ConfigFields ChangesFrom(ConfigModel other)
    {
        var fields = ConfigFields.None;
        if (!SameCities(Cities, other.Cities)) fields |= ConfigFields.Cities;
        if (DisplayMode != other.DisplayMode) fields |= ConfigFields.DisplayMode;
        if (Layout != other.Layout) fields |= ConfigFields.Layout;
        if (HourFormat != other.HourFormat) fields |= ConfigFields.HourFormat;
        if (ShowDate != other.ShowDate) fields |= ConfigFields.ShowDate;
        if (DateFormat != other.DateFormat) fields |= ConfigFields.DateFormat;
        if (ShowSeconds != other.ShowSeconds) fields |= ConfigFields.ShowSeconds;
        if (Size != other.Size) fields |= ConfigFields.Size;
        if (Opacity != other.Opacity) fields |= ConfigFields.Opacity;
        if (AlwaysOnTop != other.AlwaysOnTop) fields |= ConfigFields.AlwaysOnTop;
        if (LockPosition != other.LockPosition) fields |= ConfigFields.LockPosition;
        if (LaunchAtStartup != other.LaunchAtStartup) fields |= ConfigFields.LaunchAtStartup;
        if (Theme != other.Theme) fields |= ConfigFields.Theme;
        return fields;
    }

    internal ConfigModel WithFieldsFrom(ConfigModel source, ConfigFields fields)
    {
        var cities = fields.HasFlag(ConfigFields.Cities) ? source.Cities : Cities;
        return new ConfigModel
        {
            Cities = cities.Select(c => new CityModel { Label = c.Label, Tz = c.Tz }).ToList(),
            DisplayMode = fields.HasFlag(ConfigFields.DisplayMode) ? source.DisplayMode : DisplayMode,
            Layout = fields.HasFlag(ConfigFields.Layout) ? source.Layout : Layout,
            HourFormat = fields.HasFlag(ConfigFields.HourFormat) ? source.HourFormat : HourFormat,
            ShowDate = fields.HasFlag(ConfigFields.ShowDate) ? source.ShowDate : ShowDate,
            DateFormat = fields.HasFlag(ConfigFields.DateFormat) ? source.DateFormat : DateFormat,
            ShowSeconds = fields.HasFlag(ConfigFields.ShowSeconds) ? source.ShowSeconds : ShowSeconds,
            Size = fields.HasFlag(ConfigFields.Size) ? source.Size : Size,
            Opacity = fields.HasFlag(ConfigFields.Opacity) ? source.Opacity : Opacity,
            AlwaysOnTop = fields.HasFlag(ConfigFields.AlwaysOnTop) ? source.AlwaysOnTop : AlwaysOnTop,
            LockPosition = fields.HasFlag(ConfigFields.LockPosition) ? source.LockPosition : LockPosition,
            LaunchAtStartup = fields.HasFlag(ConfigFields.LaunchAtStartup) ? source.LaunchAtStartup : LaunchAtStartup,
            Theme = fields.HasFlag(ConfigFields.Theme) ? source.Theme : Theme,
        };
    }

    // Decides a save from the status of the save-time reload. `openedUnusable`
    // is true while the window still shows the defaults it fell back to because
    // config.json could not be loaded when it opened (#23): the user was told
    // that saving replaces the file, so a file that still cannot be read is
    // backed up and overwritten. Otherwise the window was showing the file's
    // contents, and a file that became unreadable since then is most likely
    // being edited by hand (a trailing comma, a save in progress); writing the
    // window's older copy would discard that edit, so the save stops (#102).
    public static SaveAction DecideSave(bool openedUnusable, ConfigLoadStatus diskStatus) => diskStatus switch
    {
        ConfigLoadStatus.Ok => SaveAction.Merge,
        ConfigLoadStatus.Missing => SaveAction.Overwrite,
        _ => openedUnusable ? SaveAction.Overwrite : SaveAction.Abort,
    };

    private static bool SameCities(List<CityModel> a, List<CityModel> b) =>
        a.Select(c => (c.Label, c.Tz)).SequenceEqual(b.Select(c => (c.Label, c.Tz)));

    public ConfigModel Clone() => WithFieldsFrom(this, ConfigFields.None);
}
