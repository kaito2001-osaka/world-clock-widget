using System.Collections.ObjectModel;
using System.Windows;
using Wpf.Ui.Controls;

namespace WorldClockSettings;

public partial class MainWindow : FluentWindow
{
    private readonly ObservableCollection<CityModel> _cities = new();

    // Set when config.json exists but could not be loaded: the window shows the
    // defaults, so the file is backed up before the first save replaces it.
    private bool _backupBeforeSave;

    // Set while the window shows defaults because config.json could not be
    // loaded when it opened. Only then may a save replace a file it cannot
    // read; once a save succeeds the window shows the file's contents (#102).
    private bool _openedUnusable;

    private readonly SettingsSession _session;

    public MainWindow()
    {
        InitializeComponent();

        CitiesList.ItemsSource = _cities;
        CityPicker.ItemsSource = Cities.Major;
        DateFormatBox.ItemsSource = DateFormats.Presets;
        // Live preview while typing a custom pattern (SelectionChanged only fires on pick).
        DateFormatBox.AddHandler(
            System.Windows.Controls.Primitives.TextBoxBase.TextChangedEvent,
            new System.Windows.Controls.TextChangedEventHandler((_, _) => UpdateDatePreview()));
        // ComboBox has no MaxLength of its own; its text box exists once the
        // template is applied.
        DateFormatBox.Loaded += (_, _) =>
        {
            if (DateFormatBox.Template.FindName("PART_EditableTextBox", DateFormatBox)
                    is System.Windows.Controls.TextBox box)
                box.MaxLength = ConfigModel.MaxDateFormatLength;
        };
        // The "unknown zone" message is about the text that was rejected; drop it
        // once the user edits or picks something else.
        CityPicker.AddHandler(
            System.Windows.Controls.Primitives.TextBoxBase.TextChangedEvent,
            new System.Windows.Controls.TextChangedEventHandler((_, _) => CityError.IsOpen = false));

        var configPath = ConfigModel.ConfigPath;
        var loaded = ConfigModel.LoadFile(configPath, out var status);
        LoadFromConfig(loaded);
        // Read back from the controls, so normalisation they apply (clamped
        // opacity, default date format) does not count as a user edit.
        _session = new SettingsSession(BuildConfig(), status);
        Activated += (_, _) =>
        {
            if (!_session.CanRevert) return;
            var disk = ConfigModel.LoadFile(configPath, out var diskStatus);
            if (diskStatus == ConfigLoadStatus.Ok) _session.ObserveDisk(disk);
            RevertButton.IsEnabled = _session.CanRevert;
        };
        _cities.CollectionChanged += (_, _) => UpdateAnalogWarning();

        if (status is ConfigLoadStatus.Unreadable or ConfigLoadStatus.TooLarge or ConfigLoadStatus.Invalid)
        {
            _backupBeforeSave = true;
            _openedUnusable = true;
            Loaded += (_, _) => WarnConfigNotLoaded(status);
        }
        else if (loaded.CorrectedFields.Count != 0)
        {
            _backupBeforeSave = true;
            Loaded += (_, _) => System.Windows.MessageBox.Show(this,
                Strings.ConfigCorrected(string.Join(", ", loaded.CorrectedFields), ConfigModel.BackupPath),
                Strings.WindowTitle,
                System.Windows.MessageBoxButton.OK, System.Windows.MessageBoxImage.Warning);
        }
    }

    private void WarnConfigNotLoaded(ConfigLoadStatus status)
    {
        var reason = status switch
        {
            ConfigLoadStatus.Invalid => Strings.ConfigInvalid,
            ConfigLoadStatus.TooLarge => Strings.ConfigTooLarge,
            _ => Strings.ConfigUnreadable,
        };
        System.Windows.MessageBox.Show(this,
            Strings.ConfigNotLoaded(reason, ConfigModel.BackupPath),
            Strings.WindowTitle,
            System.Windows.MessageBoxButton.OK, System.Windows.MessageBoxImage.Warning);
    }

    // ---- Populate UI from a config model ----
    private void LoadFromConfig(ConfigModel c)
    {
        _cities.Clear();
        foreach (var city in c.Cities)
            _cities.Add(new CityModel { Label = city.Label, Tz = city.Tz });

        ModeDigital.IsChecked = c.DisplayMode != "analog";
        ModeAnalog.IsChecked  = c.DisplayMode == "analog";

        LayoutVertical.IsChecked   = c.Layout != "horizontal";
        LayoutHorizontal.IsChecked = c.Layout == "horizontal";

        Toggle24.IsChecked      = c.HourFormat != 12;
        ToggleDate.IsChecked    = c.ShowDate;
        DateFormatBox.Text      = string.IsNullOrWhiteSpace(c.DateFormat) ? "ddd, MMM d" : c.DateFormat;
        DateFormatPanel.IsEnabled = c.ShowDate;
        UpdateDatePreview();
        ToggleSeconds.IsChecked = c.ShowSeconds;

        SizeSmall.IsChecked  = c.Size == "small";
        SizeMedium.IsChecked = c.Size is not ("small" or "large");
        SizeLarge.IsChecked  = c.Size == "large";

        OpacitySlider.Value = Math.Clamp(c.Opacity, 10, 100);
        OpacityValue.Text   = $"{(int)OpacitySlider.Value}%";

        ToggleTopmost.IsChecked = c.AlwaysOnTop;
        ToggleLock.IsChecked    = c.LockPosition;
        ToggleStartup.IsChecked = c.LaunchAtStartup;

        UpdateAnalogWarning();
    }

    // ---- Gather a config model from the UI ----
    private ConfigModel BuildConfig()
    {
        return new ConfigModel
        {
            Cities       = _cities.Select(c => new CityModel { Label = c.Label, Tz = c.Tz }).ToList(),
            DisplayMode  = ModeAnalog.IsChecked == true ? "analog" : "digital",
            Layout       = LayoutHorizontal.IsChecked == true ? "horizontal" : "vertical",
            HourFormat   = Toggle24.IsChecked == true ? 24 : 12,
            ShowDate     = ToggleDate.IsChecked == true,
            DateFormat   = string.IsNullOrWhiteSpace(DateFormatBox.Text) ? "ddd, MMM d" : DateFormatBox.Text.Trim(),
            ShowSeconds  = ToggleSeconds.IsChecked == true,
            Size         = SizeSmall.IsChecked == true ? "small"
                         : SizeLarge.IsChecked == true ? "large" : "medium",
            Opacity      = (int)OpacitySlider.Value,
            AlwaysOnTop  = ToggleTopmost.IsChecked == true,
            LockPosition = ToggleLock.IsChecked == true,
            LaunchAtStartup = ToggleStartup.IsChecked == true,
            Theme        = "dark",
        };
    }

    // Writing config == applying to the gadget == persisting (single action).
    private bool ApplyConfig(bool revert = false)
    {
        if (revert && !_session.CanRevert) return false;
        if (!revert && _cities.Count == 0)
        {
            System.Windows.MessageBox.Show(this,
                Strings.NeedOneCity, Strings.WindowTitle,
                System.Windows.MessageBoxButton.OK, System.Windows.MessageBoxImage.Warning);
            return false;
        }
        try
        {
            var disk = ConfigModel.Load(out var diskStatus);
            var action = ConfigModel.DecideSave(_openedUnusable, diskStatus);
            if (action == SaveAction.Abort)
            {
                // Keep both the file and the edits here so the user can retry.
                System.Windows.MessageBox.Show(this,
                    Strings.SaveStopped(diskStatus switch
                    {
                        ConfigLoadStatus.Invalid => Strings.ConfigInvalid,
                        ConfigLoadStatus.TooLarge => Strings.ConfigTooLarge,
                        _ => Strings.ConfigUnreadableNow,
                    }),
                    Strings.WindowTitle,
                    System.Windows.MessageBoxButton.OK, System.Windows.MessageBoxImage.Warning);
                return false;
            }
            var current = action == SaveAction.Merge ? disk : null;
            var edited = revert ? null : BuildConfig();
            var cfg = edited == null ? _session.Revert(current) : _session.Apply(edited, current);
            if (cfg == null)
            {
                // The last applied change was already undone outside Settings.
                RevertButton.IsEnabled = false;
                return false;
            }

            // Checked before the backup: a refused save must leave the backup
            // and _backupBeforeSave as they were, so the next Apply still keeps
            // a copy of the file it replaces. Save checks again and writes
            // nothing if the config somehow outgrew the cap since (#101).
            bool tooLarge = !cfg.FitsInFile();
            if (!tooLarge)
            {
                if (_backupBeforeSave)
                {
                    // A failed copy throws and skips the save: better no save than
                    // overwriting the only copy of the user's settings.
                    ConfigModel.BackUpExistingFile();
                    _backupBeforeSave = false;
                }
                tooLarge = !cfg.Save();
            }
            if (tooLarge)
            {
                // Nothing was written; keep the edits here, as for a stopped save.
                System.Windows.MessageBox.Show(this,
                    Strings.SaveTooLarge, Strings.WindowTitle,
                    System.Windows.MessageBoxButton.OK, System.Windows.MessageBoxImage.Warning);
                return false;
            }
            _openedUnusable = false;
            // Show what was actually written (merged values included), so
            // further edits after Apply start from the file's state.
            LoadFromConfig(cfg);
            _session.Saved(BuildConfig(), edited);
            RevertButton.IsEnabled = _session.CanRevert;
            if (revert)
            {
                CityPicker.SelectedItem = null;
                CityPicker.Text = "";
                CityError.IsOpen = false;
            }
            // Apply autostart immediately so it works even if the gadget isn't running.
            Startup.Apply(cfg.LaunchAtStartup);
            return true;
        }
        catch (Exception ex)
        {
            System.Windows.MessageBox.Show(this,
                Strings.SaveFailed(ex.Message), Strings.WindowTitle,
                System.Windows.MessageBoxButton.OK, System.Windows.MessageBoxImage.Error);
            return false;
        }
    }

    // ---- City list editing ----
    private void OnAddCity(object sender, RoutedEventArgs e)
    {
        if (_cities.Count >= ConfigModel.MaxCities)
        {
            CityError.Message = Strings.TooManyCities(ConfigModel.MaxCities);
            CityError.IsOpen = true;
            return;
        }

        CityModel? toAdd = null;

        if (CityPicker.SelectedItem is Cities.Entry entry)
        {
            toAdd = new CityModel { Label = entry.Label, Tz = entry.Tz };
        }
        else
        {
            var text = (CityPicker.Text ?? "").Trim();
            if (text.Length == 0) return;

            // Match a known major city by label (case-insensitive)...
            var known = Cities.Major.FirstOrDefault(
                m => string.Equals(m.Label, text, StringComparison.OrdinalIgnoreCase));
            if (known != null)
                toAdd = new CityModel { Label = known.Label, Tz = known.Tz };
            else if (TimeZoneIds.TryNormalize(text, out var tz))
                // ...otherwise treat the text as a raw IANA id (e.g. "Asia/Tokyo"),
                // stored in the canonical case the gadget's lookup requires.
                toAdd = new CityModel { Label = LabelFromTz(tz), Tz = tz };
            else
            {
                // A typo would otherwise be saved and show as --:-- (#29).
                CityError.Message = Strings.UnknownTimeZone(text);
                CityError.IsOpen = true;
                return;
            }
        }

        if (toAdd != null && !string.IsNullOrWhiteSpace(toAdd.Tz))
        {
            CityError.IsOpen = false;
            _cities.Add(toAdd);
            CitiesList.SelectedItem = toAdd;
            CityPicker.Text = "";
            CityPicker.SelectedItem = null;
        }
    }

    private static string LabelFromTz(string tz)
    {
        var leaf = tz.Contains('/') ? tz[(tz.LastIndexOf('/') + 1)..] : tz;
        return leaf.Replace('_', ' ');
    }

    private void OnRemoveCity(object sender, RoutedEventArgs e)
    {
        if (CitiesList.SelectedItem is CityModel c)
        {
            int idx = _cities.IndexOf(c);
            _cities.Remove(c);
            if (_cities.Count > 0)
                CitiesList.SelectedIndex = Math.Min(idx, _cities.Count - 1);
        }
    }

    private void OnMoveUp(object sender, RoutedEventArgs e)   => Move(-1);
    private void OnMoveDown(object sender, RoutedEventArgs e) => Move(+1);

    private void Move(int delta)
    {
        int i = CitiesList.SelectedIndex;
        int j = i + delta;
        if (i < 0 || j < 0 || j >= _cities.Count) return;
        _cities.Move(i, j);
        CitiesList.SelectedIndex = j;
    }

    // ---- Misc UI events ----
    private void OnOpacityChanged(object sender, RoutedPropertyChangedEventArgs<double> e)
    {
        if (OpacityValue != null) OpacityValue.Text = $"{(int)e.NewValue}%";
    }

    private void OnModeChanged(object sender, RoutedEventArgs e) => UpdateAnalogWarning();

    private void OnShowDateChanged(object sender, RoutedEventArgs e)
    {
        if (DateFormatPanel != null)
            DateFormatPanel.IsEnabled = ToggleDate.IsChecked == true;
    }

    private void OnDateFormatChanged(object sender, RoutedEventArgs e) => UpdateDatePreview();

    private void UpdateDatePreview()
    {
        if (DatePreview == null || DateFormatBox == null) return;
        var pattern = DateFormatBox.Text ?? "";
        DatePreview.Text = Strings.PreviewPrefix + DateFormats.Format(pattern, DateTime.Now);
    }

    private void UpdateAnalogWarning()
    {
        if (AnalogWarning == null) return;
        AnalogWarning.IsOpen = ModeAnalog.IsChecked == true && _cities.Count > 3;
    }

    // ---- Revert / OK / Cancel / Apply ----
    private void OnRevert(object sender, RoutedEventArgs e) => ApplyConfig(revert: true);

    private void OnOk(object sender, RoutedEventArgs e)
    {
        if (ApplyConfig()) Close();
    }

    private void OnCancel(object sender, RoutedEventArgs e) => Close();

    private void OnApply(object sender, RoutedEventArgs e) => ApplyConfig();
}
