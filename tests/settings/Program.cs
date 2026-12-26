using System.Text.Json;
using WorldClockSettings;

using var fixtures = JsonDocument.Parse(File.ReadAllText(Path.Combine(AppContext.BaseDirectory, "config-parsing.json")));
int count = 0;
foreach (var test in fixtures.RootElement.EnumerateArray())
{
    string name = test.GetProperty("name").GetString()!;
    var actual = ConfigModel.Parse(test.GetProperty("input").GetString()!);
    bool accepted = test.GetProperty("accepted").GetBoolean();
    Check((actual != null) == accepted, name + ": acceptance");
    if (actual != null)
    {
        using var output = JsonDocument.Parse(JsonSerializer.Serialize(actual));
        foreach (var field in test.GetProperty("expected").EnumerateObject())
            Check(Canonical(output.RootElement.GetProperty(field.Name)) == Canonical(field.Value),
                  name + ": " + field.Name);
        var warnings = test.GetProperty("warnings").EnumerateArray().Select(v => v.GetString()!).ToArray();
        Check(actual.CorrectedFields.SequenceEqual(warnings), name + ": warnings");

        // A no-op settings save must retain the parsed cities and other fields.
        var merged = ConfigModel.Merge(actual.Clone(), actual.Clone(), actual);
        Check(JsonSerializer.Serialize(merged) == JsonSerializer.Serialize(actual), name + ": merge");
        var roundTrip = ConfigModel.Parse(JsonSerializer.Serialize(actual));
        Check(roundTrip != null && JsonSerializer.Serialize(roundTrip) == JsonSerializer.Serialize(actual),
              name + ": round trip");
    }
    count++;
}
Console.WriteLine($"Settings: {count} shared config cases passed.");

// File-level cases the gadget's test_config.cpp checks too (#87): encodings
// and the size cap are decided before the text reaches Parse.
string dir = Path.Combine(Path.GetTempPath(), $"worldclock_settings_test_{Environment.ProcessId}");
Directory.CreateDirectory(dir);
try
{
    string path = Path.Combine(dir, "config.json");
    const string doc = "{\"cities\":[{\"label\":\"Osaka\",\"tz\":\"Asia/Tokyo\"}],\"opacity\":40}";

    // What Windows PowerShell 5.1's `>` and Out-File write by default.
    File.WriteAllText(path, doc, new System.Text.UnicodeEncoding(bigEndian: false, byteOrderMark: true));
    var utf16 = ConfigModel.LoadFile(path, out var status);
    Check(status == ConfigLoadStatus.Ok && utf16.Cities[0].Label == "Osaka" && utf16.Opacity == 40,
          "UTF-16 file: loads");

    // Ill-formed UTF-8 reads as U+FFFD; the gadget's DecodeConfigBytes matches.
    File.WriteAllBytes(path, [.. System.Text.Encoding.ASCII.GetBytes(
        "{\"cities\":[{\"label\":\"Osaka"), 0xFF, .. System.Text.Encoding.ASCII.GetBytes(
        "\",\"tz\":\"Asia/Tokyo\"}]}")]);
    var badUtf8 = ConfigModel.LoadFile(path, out status);
    Check(status == ConfigLoadStatus.Ok && badUtf8.Cities[0].Label == "Osaka�",
          "ill-formed UTF-8 file: U+FFFD");

    string Padded(long bytes) => doc + new string(' ', (int)(bytes - doc.Length));
    File.WriteAllText(path, Padded(ConfigModel.MaxFileBytes));
    var atCap = ConfigModel.LoadFile(path, out status);
    Check(status == ConfigLoadStatus.Ok && atCap.Cities[0].Label == "Osaka", "1 MiB file: loads");

    File.WriteAllText(path, Padded(ConfigModel.MaxFileBytes + 1));
    var over = ConfigModel.LoadFile(path, out status);
    Check(status == ConfigLoadStatus.TooLarge && over.Cities.Count == 4, "1 MiB + 1 byte file: too large");

    File.Delete(path);
    ConfigModel.LoadFile(path, out status);
    Check(status == ConfigLoadStatus.Missing, "no file: missing");
    ConfigModel.LoadFile(Path.Combine(dir, "gone", "config.json"), out status);
    Check(status == ConfigLoadStatus.Missing, "no folder: missing");
    string bak = path + ".bak";
    ConfigModel.BackUpFile(path, bak);
    Check(!File.Exists(bak), "backup of a missing file: nothing written");
    File.WriteAllText(path, "{\"cities\":[],}");
    ConfigModel.BackUpFile(path, bak);
    Check(File.ReadAllText(bak) == "{\"cities\":[],}", "backup of an existing file: same bytes");
    File.Delete(bak);

    // A file that exists but cannot be opened is Unreadable, never Missing: a
    // save may write over a missing file (#102 review). File.Exists is false
    // when neither the file's attributes nor its folder's listing can be
    // read, so it cannot decide this.
    File.WriteAllText(path, doc);
    using (new FileStream(path, FileMode.Open, FileAccess.Read, FileShare.None))
    {
        ConfigModel.LoadFile(path, out status);
        Check(status == ConfigLoadStatus.Unreadable, "file locked by another app: unreadable");
    }
    var lockedDir = new DirectoryInfo(Path.Combine(dir, "denied"));
    lockedDir.Create();
    var lockedFile = new FileInfo(Path.Combine(lockedDir.FullName, "config.json"));
    File.WriteAllText(lockedFile.FullName, doc);
    var me = System.Security.Principal.WindowsIdentity.GetCurrent().User!;
    var fileAcl = lockedFile.GetAccessControl();
    var denyFile = new System.Security.AccessControl.FileSystemAccessRule(me,
        System.Security.AccessControl.FileSystemRights.ReadData
            | System.Security.AccessControl.FileSystemRights.ReadAttributes,
        System.Security.AccessControl.AccessControlType.Deny);
    fileAcl.AddAccessRule(denyFile);
    lockedFile.SetAccessControl(fileAcl);
    var dirAcl = lockedDir.GetAccessControl();
    var denyList = new System.Security.AccessControl.FileSystemAccessRule(me,
        System.Security.AccessControl.FileSystemRights.ListDirectory,
        System.Security.AccessControl.AccessControlType.Deny);
    dirAcl.AddAccessRule(denyList);
    lockedDir.SetAccessControl(dirAcl);
    try
    {
        bool exists = File.Exists(lockedFile.FullName);
        ConfigModel.LoadFile(lockedFile.FullName, out status);
        Check(!exists && status == ConfigLoadStatus.Unreadable,
              $"access denied: unreadable, though File.Exists is false (exists={exists}, status={status})");
        // The backup before a recovery overwrite must fail too, so the save
        // stops instead of replacing the file with no copy kept.
        bool backupThrew = false;
        try { ConfigModel.BackUpFile(lockedFile.FullName, Path.Combine(dir, "denied.bak")); }
        catch (UnauthorizedAccessException) { backupThrew = true; }
        Check(backupThrew && !File.Exists(Path.Combine(dir, "denied.bak")), "access denied: backup throws");
    }
    finally
    {
        dirAcl.RemoveAccessRule(denyList);
        lockedDir.SetAccessControl(dirAcl);
        fileAcl.RemoveAccessRule(denyFile);
        lockedFile.SetAccessControl(fileAcl);
    }

    // #102: a file that loaded when Settings opened and then gained a trailing
    // comma in an editor reloads as Invalid, and the save stops there.
    File.WriteAllText(path, doc);
    ConfigModel.LoadFile(path, out var openStatus);
    const string handEdit = "{\"cities\":[{\"label\":\"Lisbon\",\"tz\":\"Europe/Lisbon\"}],}";
    File.WriteAllText(path, handEdit);
    ConfigModel.LoadFile(path, out status);
    Check(openStatus == ConfigLoadStatus.Ok && status == ConfigLoadStatus.Invalid
          && ConfigModel.DecideSave(openedUnusable: false, status) == SaveAction.Abort,
          "hand edit left invalid after opening: save stops");
    // Once the comma is fixed the save merges as usual.
    File.WriteAllText(path, handEdit.Replace("],}", "]}"));
    var fixedEdit = ConfigModel.LoadFile(path, out status);
    Check(status == ConfigLoadStatus.Ok && fixedEdit.Cities[0].Label == "Lisbon"
          && ConfigModel.DecideSave(openedUnusable: false, status) == SaveAction.Merge,
          "hand edit fixed: save merges");

    // #101: a file under the cap whose save would be over it. The serializer
    // escapes each "あ" as \u3042, 6 bytes for the 3 on disk, so this
    // ~540 KB file saves as ~1.08 MB. The save writes nothing.
    string tmp = path + ".settings.tmp";
    File.WriteAllText(path,
        "{\"cities\":[{\"label\":\"Osaka\",\"tz\":\"Asia/Tokyo\"}],\"theme\":\"" + new string('あ', 180_000) + "\"}");
    byte[] before = File.ReadAllBytes(path);
    var escaped = ConfigModel.LoadFile(path, out status);
    escaped.Opacity = 70;
    Check(status == ConfigLoadStatus.Ok && before.Length < ConfigModel.MaxFileBytes
          && !escaped.FitsInFile() && !escaped.SaveTo(path) && File.ReadAllBytes(path).AsSpan().SequenceEqual(before)
          && !File.Exists(tmp),
          "save that would grow past 1 MiB: refused, file unchanged");

    // A save of exactly 1 MiB is written and loads; one byte more is refused.
    var sized = new ConfigModel { Cities = { new CityModel { Label = "Osaka", Tz = "Asia/Tokyo" } }, Theme = "" };
    Check(sized.SaveTo(path), "short save: written");
    sized.Theme = new string('a', (int)(ConfigModel.MaxFileBytes - new FileInfo(path).Length));
    bool atCapSaved = sized.FitsInFile() && sized.SaveTo(path);
    long atCapLength = new FileInfo(path).Length;
    ConfigModel.LoadFile(path, out status);
    Check(atCapSaved && atCapLength == ConfigModel.MaxFileBytes && status == ConfigLoadStatus.Ok,
          $"1 MiB save: written and loads (length={atCapLength}, status={status})");
    before = File.ReadAllBytes(path);
    sized.Theme += "a";
    Check(!sized.FitsInFile() && !sized.SaveTo(path) && File.ReadAllBytes(path).AsSpan().SequenceEqual(before) && !File.Exists(tmp),
          "1 MiB + 1 byte save: refused, file unchanged");
}
finally
{
    Directory.Delete(dir, recursive: true);
}
Console.WriteLine("Settings: file loading cases passed.");

// What a save does with the save-time reload (#102), for every status, in a
// window that opened on a readable file and one that fell back to defaults.
foreach (var (opened, disk, want) in new[]
{
    (false, ConfigLoadStatus.Ok,         SaveAction.Merge),
    (false, ConfigLoadStatus.Missing,    SaveAction.Overwrite),
    (false, ConfigLoadStatus.Invalid,    SaveAction.Abort),
    (false, ConfigLoadStatus.TooLarge,   SaveAction.Abort),
    (false, ConfigLoadStatus.Unreadable, SaveAction.Abort),
    // Opened on an unusable file (#23): the user was warned that saving
    // replaces it, so a file that is still unusable is backed up and replaced.
    (true,  ConfigLoadStatus.Ok,         SaveAction.Merge),
    (true,  ConfigLoadStatus.Missing,    SaveAction.Overwrite),
    (true,  ConfigLoadStatus.Invalid,    SaveAction.Overwrite),
    (true,  ConfigLoadStatus.TooLarge,   SaveAction.Overwrite),
    (true,  ConfigLoadStatus.Unreadable, SaveAction.Overwrite),
})
    Check(ConfigModel.DecideSave(opened, disk) == want, $"save decision: opened unusable={opened}, disk={disk}");
Console.WriteLine("Settings: save decision cases passed.");

// Revert (#108) spans every successful Apply in the same window. Use a
// non-default opening config and change the gadget's toggles on both sides
// of the second Apply.
{
    var opening = ConfigModel.Default();
    opening.Opacity = 65;
    opening.LaunchAtStartup = true;
    var session = new SettingsSession(opening, ConfigLoadStatus.Ok);
    Check(!session.CanRevert, "revert: disabled at open");

    var edited = opening.Clone();
    edited.Opacity = 40;
    edited.Cities.Reverse();
    edited.LaunchAtStartup = false;
    var first = session.Apply(edited, opening);
    Check(!session.CanRevert, "revert: a failed Apply would leave no changes to undo");
    session.Saved(first, edited);
    Check(session.CanRevert, "revert: enabled after Apply");

    var disk = first.Clone();
    disk.AlwaysOnTop = true;
    edited = first.Clone();
    edited.ShowSeconds = true;
    var second = session.Apply(edited, disk);
    Check(second.AlwaysOnTop && second.ShowSeconds && second.Opacity == 40
          && !second.LaunchAtStartup && second.Cities[0].Label == "New York",
          "apply: keep the gadget toggle alongside the window edits");
    session.Saved(second, edited);

    disk = second.Clone();
    disk.LockPosition = true;
    var reverted = session.Revert(disk) ?? throw new Exception("expected changes to revert");
    var expected = opening.Clone();
    expected.AlwaysOnTop = expected.LockPosition = true;
    Check(JsonSerializer.Serialize(reverted) == JsonSerializer.Serialize(expected),
          "revert: restore cities, opacity, seconds and startup, keep both gadget toggles");
    Check(session.CanRevert, "revert: a failed write can be retried");
    session.Saved(reverted, edited: null);
    Check(!session.CanRevert, "revert: disabled after success");

    // The next Apply starts from what Revert actually saved. Only changes
    // still owned by this window can be undone.
    edited = reverted.Clone();
    edited.Opacity = 25;
    edited.Size = "large";
    var third = session.Apply(edited, reverted);
    session.Saved(third, edited);
    disk = third.Clone();
    disk.Opacity = 50;
    var retry = session.Revert(disk);
    Check(retry != null && retry.Opacity == 50 && retry.Size == opening.Size && retry.AlwaysOnTop && retry.LockPosition,
          "revert: preserve a later disk edit to the same field");
    edited = third.Clone();
    edited.Size = opening.Size;
    var restored = session.Apply(edited, disk);
    session.Saved(restored, edited);
    Check(!session.CanRevert, "revert: no changes left after a disk edit and a manual reset");
}

{
    var opening = ConfigModel.Default();
    var session = new SettingsSession(opening, ConfigLoadStatus.Ok);
    var disk = opening.Clone();
    disk.LockPosition = true;
    var merged = session.Apply(opening.Clone(), disk);
    session.Saved(merged, opening);
    Check(!session.CanRevert, "revert: a gadget-only change does not enable the button");
    var edited = merged.Clone();
    edited.AlwaysOnTop = true;
    var applied = session.Apply(edited, merged);
    session.Saved(applied, edited);
    var reverted = session.Revert(applied);
    Check(reverted != null && !reverted.AlwaysOnTop && reverted.LockPosition,
          "revert: undo a toggle made here, keep one made by the gadget");
    Check(session.Revert(merged) == null && !session.CanRevert,
          "revert: skip writing when the gadget already undid the last change");
}

foreach (var status in Enum.GetValues<ConfigLoadStatus>())
{
    var opening = ConfigModel.Default();
    var session = new SettingsSession(opening, status);
    var edited = opening.Clone();
    edited.Cities.RemoveAt(0);
    var applied = session.Apply(edited, disk: null);
    session.Saved(applied, edited);
    Check(session.CanRevert == (status is ConfigLoadStatus.Ok or ConfigLoadStatus.Missing),
          $"revert: only a valid opening state can be restored ({status})");
    if (session.CanRevert)
    {
        var reverted = session.Revert(disk: null);
        Check(reverted != null && reverted.Cities.Count == 4 && reverted.Cities[0].Label == "Tokyo",
              "revert: rebuild a missing file from the opening cities");
    }
}
Console.WriteLine("Settings: revert cases passed.");

static string Canonical(JsonElement value) => JsonSerializer.Serialize(value);
static void Check(bool ok, string message)
{
    if (!ok) throw new Exception(message);
}
