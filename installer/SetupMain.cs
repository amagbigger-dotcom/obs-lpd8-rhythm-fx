using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.Drawing;
using System.IO;
using System.IO.Compression;
using System.Reflection;
using System.Text.RegularExpressions;
using System.Threading.Tasks;
using System.Windows.Forms;
using Microsoft.Win32;

[assembly: AssemblyTitle("OBS LPD8 Rhythm FX v0.13.2 Telepítő")]
[assembly: AssemblyDescription("OBS Studio Akai LPD8 mk2 Rhythm FX plugin + Techno preset csomag telepítő")]
[assembly: AssemblyProduct("OBS LPD8 Rhythm FX")]
[assembly: AssemblyVersion("0.13.2.0")]
[assembly: AssemblyFileVersion("0.13.2.0")]

namespace ObsLpd8Setup
{
    public class SetupForm : Form
    {
        private TextBox _pathBox;
        private Button _browseBtn;
        private CheckBox _chkCore;
        private CheckBox _chkNew20;
        private CheckBox _chkLegacy;
        private ProgressBar _progress;
        private TextBox _logBox;
        private Button _installBtn;
        private Button _closeBtn;
        private Label _statusLabel;

        private static readonly Color BgDark = Color.FromArgb(24, 24, 28);
        private static readonly Color PanelDark = Color.FromArgb(34, 34, 40);
        private static readonly Color BorderDark = Color.FromArgb(58, 58, 68);
        private static readonly Color AccentOrange = Color.FromArgb(255, 107, 0);
        private static readonly Color AccentCyan = Color.FromArgb(0, 174, 239);
        private static readonly Color TextLight = Color.FromArgb(238, 238, 242);
        private static readonly Color TextMuted = Color.FromArgb(168, 172, 184);

        public SetupForm()
        {
            Text = "OBS LPD8 Rhythm FX v0.13.2 — Telepítő";
            Size = new Size(620, 500);
            MinimumSize = new Size(560, 460);
            StartPosition = FormStartPosition.CenterScreen;
            FormBorderStyle = FormBorderStyle.FixedDialog;
            MaximizeBox = false;
            BackColor = BgDark;
            ForeColor = TextLight;
            Font = new Font("Segoe UI", 9.5f);

            BuildUi();
            _pathBox.Text = DetectObsDirectory();
        }

        private void BuildUi()
        {
            // Header
            var header = new Panel
            {
                Dock = DockStyle.Top,
                Height = 68,
                BackColor = PanelDark,
                Padding = new Padding(18, 12, 18, 10)
            };
            var title = new Label
            {
                Text = "AKAI LPD8 mk2 — RHYTHM FX v0.13.2",
                Font = new Font("Segoe UI", 13f, FontStyle.Bold),
                ForeColor = AccentOrange,
                AutoSize = true,
                Location = new Point(18, 11)
            };
            var subtitle = new Label
            {
                Text = "OBS Studio Plugin DLL + GPU Shader + 20 új Techno Preset telepítő",
                Font = new Font("Segoe UI", 9f),
                ForeColor = TextMuted,
                AutoSize = true,
                Location = new Point(19, 39)
            };
            header.Controls.Add(title);
            header.Controls.Add(subtitle);

            // Target directory row
            var lblDir = new Label
            {
                Text = "OBS Studio telepítési mappa:",
                Location = new Point(20, 82),
                AutoSize = true,
                ForeColor = TextLight
            };

            _pathBox = new TextBox
            {
                Location = new Point(20, 105),
                Size = new Size(462, 26),
                BackColor = PanelDark,
                ForeColor = TextLight,
                BorderStyle = BorderStyle.FixedSingle
            };

            _browseBtn = new Button
            {
                Text = "Tallózás...",
                Location = new Point(490, 104),
                Size = new Size(96, 26),
                FlatStyle = FlatStyle.Flat,
                BackColor = PanelDark,
                ForeColor = TextLight
            };
            _browseBtn.FlatAppearance.BorderColor = BorderDark;
            _browseBtn.Click += (s, e) => BrowseObsFolder();

            // Components group
            var compPanel = new Panel
            {
                Location = new Point(20, 144),
                Size = new Size(566, 106),
                BackColor = PanelDark,
                BorderStyle = BorderStyle.FixedSingle
            };

            _chkCore = new CheckBox
            {
                Text = "Plugin DLL + GPU Shader (obs-lpd8-rhythm-fx.dll + rhythm_fx_chain.effect)",
                Location = new Point(12, 12),
                Size = new Size(540, 22),
                Checked = true,
                ForeColor = TextLight
            };

            _chkNew20 = new CheckBox
            {
                Text = "20 új v0.13 Techno Preset (13_industrial_schranz ... 32_live_dj_set_starter)",
                Location = new Point(12, 40),
                Size = new Size(540, 22),
                Checked = true,
                ForeColor = AccentCyan
            };

            _chkLegacy = new CheckBox
            {
                Text = "Korábbi / Alap Preset Csomag is (01–12 + lpd8_default_programs.json)",
                Location = new Point(12, 68),
                Size = new Size(540, 22),
                Checked = false,
                ForeColor = TextMuted
            };

            compPanel.Controls.Add(_chkCore);
            compPanel.Controls.Add(_chkNew20);
            compPanel.Controls.Add(_chkLegacy);

            // Progress & Log
            _statusLabel = new Label
            {
                Text = "Kész a telepítésre.",
                Location = new Point(20, 262),
                Size = new Size(566, 20),
                ForeColor = TextMuted
            };

            _progress = new ProgressBar
            {
                Location = new Point(20, 286),
                Size = new Size(566, 14),
                Style = ProgressBarStyle.Continuous
            };

            _logBox = new TextBox
            {
                Location = new Point(20, 310),
                Size = new Size(566, 98),
                Multiline = true,
                ReadOnly = true,
                ScrollBars = ScrollBars.Vertical,
                BackColor = Color.FromArgb(16, 16, 20),
                ForeColor = Color.FromArgb(190, 220, 200),
                BorderStyle = BorderStyle.FixedSingle,
                Font = new Font("Consolas", 8.5f)
            };

            // Bottom buttons
            _installBtn = new Button
            {
                Text = "Telepítés",
                Location = new Point(382, 418),
                Size = new Size(106, 32),
                FlatStyle = FlatStyle.Flat,
                BackColor = AccentOrange,
                ForeColor = Color.White,
                Font = new Font("Segoe UI", 9.5f, FontStyle.Bold)
            };
            _installBtn.FlatAppearance.BorderSize = 0;
            _installBtn.Click += async (s, e) => await RunInstallAsync();

            _closeBtn = new Button
            {
                Text = "Bezárás",
                Location = new Point(496, 418),
                Size = new Size(90, 32),
                FlatStyle = FlatStyle.Flat,
                BackColor = PanelDark,
                ForeColor = TextLight
            };
            _closeBtn.FlatAppearance.BorderColor = BorderDark;
            _closeBtn.Click += (s, e) => Close();

            Controls.Add(header);
            Controls.Add(lblDir);
            Controls.Add(_pathBox);
            Controls.Add(_browseBtn);
            Controls.Add(compPanel);
            Controls.Add(_statusLabel);
            Controls.Add(_progress);
            Controls.Add(_logBox);
            Controls.Add(_installBtn);
            Controls.Add(_closeBtn);
        }

        private static string DetectObsDirectory()
        {
            string[] regKeys = {
                @"SOFTWARE\OBS Studio",
                @"SOFTWARE\WOW6432Node\OBS Studio"
            };
            foreach (string rk in regKeys)
            {
                try
                {
                    using (var key = Registry.LocalMachine.OpenSubKey(rk))
                    {
                        if (key != null)
                        {
                            var val = key.GetValue("") as string;
                            if (!string.IsNullOrWhiteSpace(val) && Directory.Exists(val))
                                return val;
                        }
                    }
                }
                catch { }
            }

            string[] uninstallKeys = {
                @"SOFTWARE\Microsoft\Windows\CurrentVersion\Uninstall\OBS Studio",
                @"SOFTWARE\WOW6432Node\Microsoft\Windows\CurrentVersion\Uninstall\OBS Studio"
            };
            foreach (string uk in uninstallKeys)
            {
                try
                {
                    using (var key = Registry.LocalMachine.OpenSubKey(uk))
                    {
                        if (key != null)
                        {
                            var loc = key.GetValue("InstallLocation") as string;
                            if (!string.IsNullOrWhiteSpace(loc) && Directory.Exists(loc))
                                return loc.TrimEnd('\\', '/');
                            var uninst = key.GetValue("UninstallString") as string;
                            if (!string.IsNullOrWhiteSpace(uninst))
                            {
                                string cleaned = uninst.Trim().Trim('"');
                                string parent = Path.GetDirectoryName(cleaned);
                                if (!string.IsNullOrWhiteSpace(parent) && Directory.Exists(parent))
                                    return parent;
                            }
                        }
                    }
                }
                catch { }
            }

            string[] candidates = {
                @"C:\Program Files\obs-studio",
                @"C:\Program Files (x86)\obs-studio",
                @"D:\Program Files\obs-studio",
                @"E:\Program Files\obs-studio",
                @"C:\Program Files (x86)\Steam\steamapps\common\OBS Studio",
                @"D:\SteamLibrary\steamapps\common\OBS Studio"
            };
            foreach (var c in candidates)
            {
                if (Directory.Exists(c)) return c;
            }
            return @"C:\Program Files\obs-studio";
        }

        private void BrowseObsFolder()
        {
            using (var dlg = new FolderBrowserDialog())
            {
                dlg.Description = "Válaszd ki az OBS Studio gyökérmappáját (pl. C:\\Program Files\\obs-studio):";
                if (Directory.Exists(_pathBox.Text))
                    dlg.SelectedPath = _pathBox.Text;
                if (dlg.ShowDialog(this) == DialogResult.OK)
                    _pathBox.Text = dlg.SelectedPath;
            }
        }

        private void AppendLog(string line)
        {
            if (InvokeRequired)
            {
                BeginInvoke((Action)(() => AppendLog(line)));
                return;
            }
            _logBox.AppendText(line + Environment.NewLine);
        }

        private static List<Process> GetRunningObsProcesses()
        {
            var list = new List<Process>();
            foreach (var name in new[] { "obs64", "obs32", "obs" })
            {
                try { list.AddRange(Process.GetProcessesByName(name)); } catch { }
            }
            return list;
        }

        private bool EnsureObsClosed(bool installingDll)
        {
            if (!installingDll) return true;

            while (true)
            {
                var procs = GetRunningObsProcesses();
                if (procs.Count == 0) break;

                var res = MessageBox.Show(
                    "Az OBS Studio jelenleg fut, ezért az obs-lpd8-rhythm-fx.dll fájl zárolva van.\n\n" +
                    "• Igen: OBS Studio automatikus bezárása és folytatás\n" +
                    "• Nem: Újraellenőrzés (ha kézzel bezártad)\n" +
                    "• Mégse: Telepítés megszakítása",
                    "OBS Studio fut",
                    MessageBoxButtons.YesNoCancel,
                    MessageBoxIcon.Warning);

                if (res == DialogResult.Cancel) return false;
                if (res == DialogResult.Yes)
                {
                    foreach (var p in procs)
                    {
                        try
                        {
                            p.CloseMainWindow();
                            if (!p.WaitForExit(4000)) p.Kill();
                        }
                        catch { }
                    }
                }
            }
            return true;
        }

        private static bool ShouldIncludeEntry(string entryPath, bool incCore, bool incNew20, bool incLegacy)
        {
            string norm = entryPath.Replace('\\', '/');
            if (norm.EndsWith("/")) return false;

            if (norm.StartsWith("obs-plugins/", StringComparison.OrdinalIgnoreCase) ||
                norm.StartsWith("data/obs-plugins/obs-lpd8-rhythm-fx/effects/", StringComparison.OrdinalIgnoreCase))
            {
                return incCore;
            }

            if (norm.StartsWith("data/obs-plugins/obs-lpd8-rhythm-fx/presets/", StringComparison.OrdinalIgnoreCase))
            {
                string fileName = Path.GetFileName(norm);
                bool isNew20 = Regex.IsMatch(fileName, @"^(1[3-9]|2[0-9]|3[0-2])_.*\.json$", RegexOptions.IgnoreCase);
                return isNew20 ? incNew20 : incLegacy;
            }

            return false;
        }

        public static int ExtractPayload(string targetDir, bool incCore, bool incNew20, bool incLegacy, Action<string> log, Action<int, int> onProgress)
        {
            var asm = Assembly.GetExecutingAssembly();
            string resName = null;
            foreach (var name in asm.GetManifestResourceNames())
            {
                if (name.EndsWith("payload.zip", StringComparison.OrdinalIgnoreCase))
                {
                    resName = name;
                    break;
                }
            }
            if (resName == null)
                throw new InvalidOperationException("Beágyazott payload.zip nem található az EXE-ben.");

            int copied = 0;
            using (var stream = asm.GetManifestResourceStream(resName))
            using (var zip = new ZipArchive(stream, ZipArchiveMode.Read))
            {
                var selected = new List<ZipArchiveEntry>();
                foreach (var entry in zip.Entries)
                {
                    if (ShouldIncludeEntry(entry.FullName, incCore, incNew20, incLegacy))
                        selected.Add(entry);
                }

                int total = selected.Count;
                for (int i = 0; i < total; i++)
                {
                    var entry = selected[i];
                    string relPath = entry.FullName.Replace('/', Path.DirectorySeparatorChar);
                    string destPath = Path.Combine(targetDir, relPath);
                    string dir = Path.GetDirectoryName(destPath);
                    if (!Directory.Exists(dir)) Directory.CreateDirectory(dir);
                    if (File.Exists(destPath))
                    {
                        var attrs = File.GetAttributes(destPath);
                        if ((attrs & FileAttributes.ReadOnly) != 0)
                            File.SetAttributes(destPath, attrs & ~FileAttributes.ReadOnly);
                    }

                    entry.ExtractToFile(destPath, true);
                    copied++;
                    if (log != null) log("OK: " + entry.FullName);
                    if (onProgress != null) onProgress(i + 1, total);
                }
            }
            return copied;
        }

        private async Task RunInstallAsync()
        {
            string targetDir = _pathBox.Text.Trim();
            if (string.IsNullOrEmpty(targetDir))
            {
                MessageBox.Show("Adj meg egy érvényes OBS Studio mappát!", "Hiányzó útvonal", MessageBoxButtons.OK, MessageBoxIcon.Error);
                return;
            }

            if (!Directory.Exists(Path.Combine(targetDir, "obs-plugins")) &&
                !Directory.Exists(Path.Combine(targetDir, "bin")))
            {
                var confirm = MessageBox.Show(
                    string.Format("A megadott mappában nem látszik OBS Studio telepítés:\n{0}\n\nBiztosan ide szeretnéd telepíteni a fájlokat?", targetDir),
                    "OBS mappa megerősítés",
                    MessageBoxButtons.YesNo,
                    MessageBoxIcon.Question);
                if (confirm != DialogResult.Yes) return;
            }

            bool incCore = _chkCore.Checked;
            bool incNew20 = _chkNew20.Checked;
            bool incLegacy = _chkLegacy.Checked;

            if (!incCore && !incNew20 && !incLegacy)
            {
                MessageBox.Show("Válassz ki legalább egy telepítendő komponenst!", "Nincs kijelölés", MessageBoxButtons.OK, MessageBoxIcon.Warning);
                return;
            }

            if (!EnsureObsClosed(incCore)) return;

            _installBtn.Enabled = false;
            _browseBtn.Enabled = false;
            _logBox.Clear();
            _statusLabel.Text = "Telepítés folyamatban...";
            _statusLabel.ForeColor = AccentCyan;
            _progress.Value = 0;

            try
            {
                int count = await Task.Run(() => ExtractPayload(
                    targetDir,
                    incCore,
                    incNew20,
                    incLegacy,
                    AppendLog,
                    (cur, tot) =>
                    {
                        if (!IsDisposed && IsHandleCreated)
                        {
                            BeginInvoke((Action)(() =>
                            {
                                if (!IsDisposed)
                                {
                                    _progress.Maximum = Math.Max(1, tot);
                                    _progress.Value = Math.Min(tot, cur);
                                }
                            }));
                        }
                    }));

                _statusLabel.Text = string.Format("Kész! {0} fájl sikeresen telepítve.", count);
                _statusLabel.ForeColor = Color.FromArgb(110, 230, 140);
                MessageBox.Show(
                    string.Format("Sikeres telepítés! ({0} fájl bemásolva ide:\n{1})\n\nIndítsd el az OBS Studio-t, és töltsd be a preseteket a Dock BETÖLTÉS gombjával.", count, targetDir),
                    "Telepítés kész",
                    MessageBoxButtons.OK,
                    MessageBoxIcon.Information);
            }
            catch (Exception ex)
            {
                _statusLabel.Text = "Hiba a telepítés során!";
                _statusLabel.ForeColor = Color.FromArgb(255, 110, 110);
                AppendLog("HIBA: " + ex.Message);
                MessageBox.Show("Telepítési hiba:\n" + ex.Message, "Hiba", MessageBoxButtons.OK, MessageBoxIcon.Error);
            }
            finally
            {
                _installBtn.Enabled = true;
                _browseBtn.Enabled = true;
            }
        }

        [STAThread]
        public static int Main(string[] args)
        {
            if (args.Length >= 2 && args[0] == "--silent")
            {
                string target = args[1];
                bool incLegacy = args.Length >= 3 && args[2] == "--all";
                ExtractPayload(target, true, true, incLegacy, Console.WriteLine, null);
                return 0;
            }

            Application.EnableVisualStyles();
            Application.SetCompatibleTextRenderingDefault(false);
            Application.Run(new SetupForm());
            return 0;
        }
    }
}
