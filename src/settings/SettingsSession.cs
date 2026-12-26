namespace WorldClockSettings;

// One Settings window. The baseline follows each successful save, while
// Revert always goes back to the values shown when the window opened.
internal sealed class SettingsSession
{
    private readonly ConfigModel? _opening;
    private ConfigModel _baseline;
    private ConfigFields _applied;

    public SettingsSession(ConfigModel shown, ConfigLoadStatus status)
    {
        _baseline = shown;
        if (status is ConfigLoadStatus.Ok or ConfigLoadStatus.Missing)
            _opening = shown.Clone();
    }

    public bool CanRevert => _applied != ConfigFields.None;

    public ConfigModel Apply(ConfigModel edited, ConfigModel? disk) =>
        disk == null ? edited : ConfigModel.Merge(_baseline, edited, disk);

    // A later change on disk supersedes even a field we applied. Check when
    // Settings regains focus and again on click, before discarding any drafts.
    public void ObserveDisk(ConfigModel disk) => _applied &= ~disk.ChangesFrom(_baseline);

    public ConfigModel? Revert(ConfigModel? disk)
    {
        if (disk != null) ObserveDisk(disk);
        if (_opening == null || !CanRevert) return null;
        return (disk ?? _baseline).WithFieldsFrom(_opening, _applied);
    }

    // Called only after the write succeeds. A Revert has no pending edits.
    public void Saved(ConfigModel shown, ConfigModel? edited)
    {
        if (edited == null || _opening == null)
        {
            _applied = ConfigFields.None;
        }
        else
        {
            // Remember edits across Apply clicks, but forget fields taken
            // from disk (e.g. the gadget's menu) or set back by the user.
            _applied |= edited.ChangesFrom(_baseline);
            _applied &= ~shown.ChangesFrom(edited);
            _applied &= shown.ChangesFrom(_opening);
        }
        _baseline = shown;
    }
}
