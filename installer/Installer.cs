// Installs the exact mod set this pack was made with. The mods themselves are not included: each one is
// downloaded by the player from its own Nexus page, then checked against files.txt before anything is installed.
// Built with the C# compiler that ships with Windows (C# 5), see build.ps1.
using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.Drawing;
using System.IO;
using System.Reflection;
using System.Security.Cryptography;
using System.Text;
using System.Text.RegularExpressions;
using System.Threading;
using System.Windows.Forms;
using Microsoft.Win32;

class Archive { public int Mod, File; public string Name, Sha, Path; public long Size; public string Url { get { return "https://www.nexusmods.com/mewgenics/mods/" + Mod + "?tab=files&file_id=" + File; } } }
class Target { public int Archive; public string Rel, Sha; }
class Stop : Exception { public Stop(string m) : base(m) { } }

class Core {
    public const uint GameStamp = 0x6A9C51E5;                       // Mewgenics 1.1.21239
    public const string CoopSha = "e6dc53b791f67461c424f8f79eed22f09497222d450b3abb69cd8187803e7276";   // mewcoop.dll 142.1
    public Action<string> Log; public Action<int, int> Progress; public Func<string, bool> Ask; public volatile bool Cancel;
    public bool OpenBrowser = true; public string BackupRoot;
    public readonly List<Archive> Archives = new List<Archive>(); readonly List<Target> targets = new List<Target>(); Archive coopZip;
    readonly Dictionary<string, bool> rejected = new Dictionary<string, bool>();

    static Stream Res(string n) { return Assembly.GetExecutingAssembly().GetManifestResourceStream(n); }
    static string Text(string n) { using (StreamReader r = new StreamReader(Res(n), Encoding.UTF8)) return r.ReadToEnd(); }
    public Core() {
        foreach (string l in Text("files.txt").Split('\n')) { string[] p = l.Split('\t');
            if (p[0] == "A") Archives.Add(new Archive { Mod = int.Parse(p[1]), File = int.Parse(p[2]), Name = p[3], Size = long.Parse(p[4]), Sha = p[5] });
            else if (p[0] == "C") coopZip = new Archive { Name = p[1], Size = long.Parse(p[2]), Sha = p[3] };
            else if (p[0] == "F") targets.Add(new Target { Archive = int.Parse(p[1]), Rel = p[2], Sha = p[3] }); } }

    public static string Sha(string f) { using (SHA256 h = SHA256.Create()) using (FileStream s = new FileStream(f, FileMode.Open, FileAccess.Read, FileShare.Read))
        return BitConverter.ToString(h.ComputeHash(s)).Replace("-", "").ToLowerInvariant(); }

    public static string FindGame() {
        List<string> libs = new List<string>(); string steam = null;
        try { steam = Registry.GetValue(@"HKEY_CURRENT_USER\Software\Valve\Steam", "SteamPath", null) as string; } catch (Exception) { }
        if (steam == null) return "";
        libs.Add(steam); string v = Path.Combine(steam, @"steamapps\libraryfolders.vdf");
        if (File.Exists(v)) foreach (Match m in Regex.Matches(File.ReadAllText(v), "\"path\"\\s+\"([^\"]+)\"")) libs.Add(m.Groups[1].Value.Replace(@"\\", @"\"));
        foreach (string l in libs) { string g = Path.Combine(l.Replace('/', '\\'), @"steamapps\common\Mewgenics"); if (File.Exists(Path.Combine(g, "Mewgenics.exe"))) return g; }
        return ""; }

    public static string FindDownloads() {
        string d = null; try { d = Registry.GetValue(@"HKEY_CURRENT_USER\Software\Microsoft\Windows\CurrentVersion\Explorer\User Shell Folders", "{374DE290-123F-4565-9164-39C4925E467B}", null) as string; } catch (Exception) { }
        if (string.IsNullOrEmpty(d)) d = @"%USERPROFILE%\Downloads";
        return Environment.ExpandEnvironmentVariables(d); }

    static uint Stamp(string exe) { using (BinaryReader r = new BinaryReader(new FileStream(exe, FileMode.Open, FileAccess.Read, FileShare.ReadWrite))) {
        r.BaseStream.Position = 0x3C; int pe = r.ReadInt32(); r.BaseStream.Position = pe + 8; return r.ReadUInt32(); } }

    void Check() { if (Cancel) throw new Stop("Cancelled. Nothing in the game folder was changed."); }

    bool Find(Archive a, string[] dirs) {
        foreach (string d in dirs) { if (!Directory.Exists(d)) continue;
            string[] fs; try { fs = Directory.GetFiles(d); } catch (Exception) { continue; }
            foreach (string f in fs) {
                try { FileInfo i = new FileInfo(f); string key = f + "|" + i.LastWriteTimeUtc.Ticks + "|" + a.File;
                    if (i.Length != a.Size || rejected.ContainsKey(key)) continue;
                    if (Sha(f) == a.Sha) { a.Path = f; return true; }
                    rejected[key] = true; }
                catch (IOException) { } catch (UnauthorizedAccessException) { } } }   // still being written: look again next time
        return false; }

    static void CopyDir(string from, string to) { Directory.CreateDirectory(to);
        foreach (string f in Directory.GetFiles(from)) File.Copy(f, Path.Combine(to, Path.GetFileName(f)));
        foreach (string d in Directory.GetDirectories(from)) CopyDir(d, Path.Combine(to, Path.GetFileName(d))); }

    static void Unpack(string tar, string file, string to) {
        ProcessStartInfo si = new ProcessStartInfo(tar, "-xf \"" + file + "\" -C \"" + to + "\"") { UseShellExecute = false, CreateNoWindow = true };
        using (Process p = Process.Start(si)) { p.WaitForExit(); if (p.ExitCode != 0) throw new Stop("Could not unpack " + file); } }

    static void Busy() { foreach (string n in new[] { "Mewgenics", "Mewtator", "mewcoop_loader" }) if (Process.GetProcessesByName(n).Length > 0) throw new Stop("Close Mewgenics and Mewtator first, then press Install again."); }

    public void Run(string game, string downloads) {
        game = Path.GetFullPath(game).TrimEnd('\\'); string exe = Path.Combine(game, "Mewgenics.exe");
        if (!File.Exists(exe)) throw new Stop("Mewgenics.exe is not in that folder.");
        if (game.IndexOfAny("!%^&".ToCharArray()) >= 0) throw new Stop("The game folder's path contains ! % ^ or &, which the co-op launcher can't handle.");
        if (Stamp(exe) != GameStamp) throw new Stop("This pack only works with Mewgenics 1.1.21239, and this is a different version.\r\nBoth players need that exact version.");
        Busy();
        string[] dirs = { downloads, AppDomain.CurrentDomain.BaseDirectory };
        string coop = Path.Combine(game, "FFB Co-op"), dll = Path.Combine(coop, "mewcoop.dll"); bool addCoop = false;
        bool right = File.Exists(dll) && Sha(dll) == CoopSha && File.Exists(Path.Combine(coop, "mewcoop_loader.exe")), setUp = File.Exists(Path.Combine(coop, "mewcoop.json"));
        if (right && setUp) Log("OK  FFB Co-op v142.1 is already installed");
        else if (Find(coopZip, dirs)) { addCoop = true; Log("OK  FFB Co-op v142.1"); }
        else if (!Ask((File.Exists(dll) ? (right ? "FFB Co-op has not been set up yet. Start it once on its own first." : "Your FFB Co-op is not v142.1, the version this pack was made for. Both players need the same version.")
            : "FFB Co-op isn't installed in this game folder. You need v142.1 to play together; get it from ffbcoop.com and start it once.") + "\n\nInstall the mods anyway?")) throw new Stop("Stopped. Nothing was changed.");

        // 1. downloads
        int n = 0; List<string> leftOut = new List<string>();
        foreach (Archive a in Archives) { Check(); Progress(n, Archives.Count * 2); a.Path = null;
            if (!Find(a, dirs)) {
                if (a.File == 0) {   // our fixed build: not on Nexus, only in the mod files
                    if (!Ask("The " + a.Name + " file isn't in this folder. It comes with the mod files and isn't on Nexus.\n\nInstall without it? Co-op only works if both players leave it out.")) throw new Stop("Stopped. Nothing was changed.");
                    leftOut.Add(a.Name.StartsWith("Furniture Sale") ? "FurnitureSale" : "BiggerWallet"); Log("Leaving out " + a.Name); n++; continue; }
                if (!OpenBrowser) throw new Stop("Missing download: " + a.Name + " " + a.Url);
                Log("Opening " + a.Name + " on Nexus. If the download doesn't start, log in and press Manual or Slow download.");
                Process.Start(a.Url);
                while (!Find(a, dirs)) { for (int i = 0; i < 10; i++) { Check(); Thread.Sleep(100); } } }
            Log("OK  " + a.Name); n++; }

        // 2. unpack to a temporary folder and check every file before touching the game
        string tmp = Path.Combine(Path.GetTempPath(), "mgpack-" + Guid.NewGuid().ToString("N").Substring(0, 8));
        try {
            string stage = Path.Combine(tmp, "s"); Directory.CreateDirectory(stage); string tar = Path.Combine(Environment.SystemDirectory, "tar.exe");
            if (!File.Exists(tar)) throw new Stop("Windows' tar.exe is missing. Windows 10 (1803) or later is needed.");
            for (int k = 0; k < Archives.Count; k++) { if (Archives[k].Path == null) continue; Check(); Progress(Archives.Count + k, Archives.Count * 2); Log("Unpacking " + Archives[k].Name);
                string x = Path.Combine(tmp, "x" + k); Directory.CreateDirectory(x);
                Unpack(tar, Archives[k].Path, x);
                Dictionary<string, string> have = new Dictionary<string, string>();
                foreach (string f in Directory.GetFiles(x, "*", SearchOption.AllDirectories)) have[Sha(f)] = f;
                foreach (Target t in targets) if (t.Archive == k) { string src; if (!have.TryGetValue(t.Sha, out src)) throw new Stop("A file is missing from " + Archives[k].Name + ": " + t.Rel);
                    string to = Path.Combine(stage, t.Rel); Directory.CreateDirectory(Path.GetDirectoryName(to)); File.Copy(src, to); } }
            foreach (string r in Assembly.GetExecutingAssembly().GetManifestResourceNames()) if (r.StartsWith("payload/")) {
                string to = Path.Combine(stage, r.Substring(8).Replace('/', '\\')); Directory.CreateDirectory(Path.GetDirectoryName(to));
                using (Stream s = Res(r)) using (FileStream o = File.Create(to)) s.CopyTo(o); }
            string mods = Path.Combine(stage, @"Mewtator\mods"), live = Path.Combine(game, @"Mewtator\mods"); StringBuilder dlls = new StringBuilder();
            if (leftOut.Count > 0) { string ml = Path.Combine(mods, "modlist.txt"); File.WriteAllLines(ml, Array.FindAll(File.ReadAllLines(ml), delegate(string l) { return !leftOut.Contains(l.Trim()); }), new UTF8Encoding(false)); }
            foreach (string m in File.ReadAllLines(Path.Combine(mods, "modlist.txt"))) if (m.Trim() != "") { string[] ds = Directory.GetFiles(Path.Combine(mods, m.Trim()), "*.dll"); Array.Sort(ds, StringComparer.OrdinalIgnoreCase);
                foreach (string d in ds) dlls.Append(Path.Combine(live, m.Trim(), Path.GetFileName(d)) + "\r\n"); }
            UTF8Encoding utf8 = new UTF8Encoding(false); File.WriteAllText(Path.Combine(mods, "mewtator_dll_manifest.txt"), dlls.ToString(), utf8);
            File.WriteAllText(Path.Combine(stage, @"Mewtator\config.json"), "{\r\n  \"game_install_dir\": \"" + game.Replace("\\", "\\\\") + "\",\r\n  \"mod_folder\": \"" + live.Replace("\\", "\\\\")
                + "\",\r\n  \"language\": \"English\",\r\n  \"dll_injection_enabled\": true,\r\n  \"mewtator_intro_enabled\": false\r\n}\r\n", utf8);
            string ini = null; foreach (string f in Directory.GetFiles(tmp, "chainloader.ini", SearchOption.AllDirectories)) ini = f;
            if (ini == null) throw new Stop("chainloader.ini is missing from the Mewjector download.");
            string iniText = Regex.Replace(File.ReadAllText(ini), @"(?m)^MewtatorManifest=[^\r\n]*", delegate { return "MewtatorManifest=" + Path.Combine(live, "mewtator_dll_manifest.txt"); });
            // Logging off: in co-op, FFB Co-op catches ~1,000 faults a second and Mewjector's VEH logs each one, which drops the game to ~4 fps.
            iniText = Regex.Replace(iniText, @"(?m)^Logging=[^\r\n]*", "Logging=0");
            File.WriteAllText(Path.Combine(stage, "chainloader.ini"), iniText, utf8);

            if (addCoop) { Log("Unpacking FFB Co-op"); string x = Path.Combine(stage, "FFB Co-op"); Directory.CreateDirectory(x); Unpack(tar, coopZip.Path, x);
                if (Sha(Path.Combine(x, "mewcoop.dll")) != CoopSha) throw new Stop("The FFB Co-op download is not v142.1.");
                if (setUp) File.Delete(Path.Combine(x, "mewcoop.json")); }   // keep the player's own settings and host code

            // 3. back up, then install
            Check(); Busy(); string when = DateTime.Now.ToString("yyyy-MM-dd HHmmss");
            string saves = Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.ApplicationData), @"Glaiel Games\Mewgenics");
            string sb = Path.Combine(BackupRoot ?? Environment.GetFolderPath(Environment.SpecialFolder.MyDocuments), "Mewgenics save backup " + when);
            if (Directory.Exists(saves)) { Log("Backing up your saves to " + sb); CopyDir(saves, sb); }
            string old = Path.Combine(game, "Replaced by mod pack " + when); bool any = false;
            List<string> parts = new List<string>(); foreach (string f in Directory.GetFiles(stage)) parts.Add(Path.GetFileName(f));
            foreach (string f in Directory.GetFileSystemEntries(Path.Combine(stage, "Mewtator"))) if (Path.GetFileName(f) != "mods") parts.Add(@"Mewtator\" + Path.GetFileName(f));
            foreach (string f in Directory.GetFileSystemEntries(mods)) parts.Add(@"Mewtator\mods\" + Path.GetFileName(f));
            if (addCoop) foreach (string f in Directory.GetFiles(Path.Combine(stage, "FFB Co-op"))) parts.Add(@"FFB Co-op\" + Path.GetFileName(f));   // file by file: logs and save backups in that folder stay
            Log("Installing");
            foreach (string p in parts) { string from = Path.Combine(stage, p), to = Path.Combine(game, p), bak = Path.Combine(old, p);
                if (Directory.Exists(to)) { Directory.CreateDirectory(Path.GetDirectoryName(bak)); Directory.Move(to, bak); any = true; }
                else if (File.Exists(to)) { Directory.CreateDirectory(Path.GetDirectoryName(bak)); File.Move(to, bak); any = true; }
                Directory.CreateDirectory(Path.GetDirectoryName(to)); if (Directory.Exists(from)) CopyDir(from, to); else File.Copy(from, to); }
            foreach (string gone in new[] { "TerminatrixMod" }) { string to = Path.Combine(live, gone), bak = Path.Combine(old, @"Mewtator\mods\" + gone);   // mods dropped from the pack
                if (Directory.Exists(to)) { Directory.CreateDirectory(Path.GetDirectoryName(bak)); Directory.Move(to, bak); any = true; Log("Removed " + gone + ": no longer in the pack"); } }
            // Relay off: FFB Co-op's relay is in Helsinki (~110 ms from the US). With it off, friends join by IP, e.g. over Tailscale.
            string cj = Path.Combine(coop, "mewcoop.json");
            if (File.Exists(cj)) { string j = File.ReadAllText(cj), j2 = Regex.Replace(j, "(\"relay\"\\s*:\\s*)true", "${1}false");
                if (j2 != j) { string bak = Path.Combine(old, @"FFB Co-op\mewcoop.json"); Directory.CreateDirectory(Path.GetDirectoryName(bak)); File.Copy(cj, bak, true); any = true; File.WriteAllText(cj, j2, utf8); }
                Log(Regex.IsMatch(j2, "\"relay\"\\s*:\\s*false") ? "FFB Co-op relay is off: join the host by IP address (see the README)." : "Set \"relay\": false in FFB Co-op\\mewcoop.json yourself (see the README)."); }
            else Log("Start FFB Co-op once, then set \"relay\": false in FFB Co-op\\mewcoop.json (see the README).");
            int done = 0; foreach (Target t in targets) if (Archives[t.Archive].Path == null) continue; else if (Sha(Path.Combine(game, t.Rel)) == t.Sha) done++; else throw new Stop("Check failed after installing: " + t.Rel);
            if (any) Log("Your previous files were moved to " + old);
            Progress(1, 1); Log(""); Log("Done: " + done + " files installed and checked.");
            Log("Co-op: run \"Play Co-op (modded).bat\" in the game folder."); Log("Solo: open Mewtator\\Mewtator.exe and launch from there."); }
        catch (UnauthorizedAccessException e) { throw new Stop("Windows blocked a file: " + e.Message + "\r\nClose the game, then try again (as administrator if it still fails)."); }
        finally { try { Directory.Delete(tmp, true); } catch (Exception) { } } }
}

class Window : Form {
    readonly TextBox game = new TextBox(), down = new TextBox(), log = new TextBox(); readonly ProgressBar bar = new ProgressBar(); readonly Button go = new Button(); Core core; bool running;
    TextBox Row(string label, TextBox t, string v, int y) {
        Controls.Add(new Label { Text = label, Left = 12, Top = y + 4, Width = 120 }); t.SetBounds(135, y, 400, 24); t.Text = v; t.Anchor = AnchorStyles.Top | AnchorStyles.Left | AnchorStyles.Right; Controls.Add(t);
        Button b = new Button { Text = "Browse...", Anchor = AnchorStyles.Top | AnchorStyles.Right }; b.SetBounds(543, y - 1, 80, 26);
        b.Click += delegate { using (FolderBrowserDialog d = new FolderBrowserDialog { SelectedPath = t.Text }) if (d.ShowDialog(this) == DialogResult.OK) t.Text = d.SelectedPath; }; Controls.Add(b); return t; }
    public Window() {
        Text = "Mewgenics co-op mod pack"; ClientSize = new Size(635, 440); MinimumSize = new Size(560, 380); Font = new Font("Segoe UI", 9); StartPosition = FormStartPosition.CenterScreen;
        Row("Game folder", game, Core.FindGame(), 14); Row("Browser downloads", down, Core.FindDownloads(), 46);
        log.Multiline = true; log.ReadOnly = true; log.ScrollBars = ScrollBars.Vertical; log.BackColor = Color.White; log.SetBounds(12, 82, 611, 305); log.Anchor = AnchorStyles.Top | AnchorStyles.Bottom | AnchorStyles.Left | AnchorStyles.Right; Controls.Add(log);
        bar.SetBounds(12, 400, 500, 26); bar.Anchor = AnchorStyles.Bottom | AnchorStyles.Left | AnchorStyles.Right; Controls.Add(bar);
        go.Text = "Install"; go.SetBounds(523, 399, 100, 28); go.Anchor = AnchorStyles.Bottom | AnchorStyles.Right; go.Click += Click; Controls.Add(go);
        Say("This installs 22 mods, Mewtator and Mewjector for playing Mewgenics with FFB Co-op."); Say(""); Say("If you were given the mod files, put this program in the same folder as them and press Install.");
        Say(""); Say("Otherwise:"); Say("1. Install FFB Co-op v142.1 (ffbcoop.com) and start it once."); Say("2. Log in to nexusmods.com in your browser.");
        Say("3. Press Install. Each mod's Nexus page opens in turn; this window carries on when its file has downloaded."); Say("");
        Say("Your saves are backed up first, and any files replaced are kept in the game folder."); Say(""); }
    void Say(string s) { log.AppendText(s + "\r\n"); }
    void UI(Action a) { if (IsDisposed) return; try { Invoke(a); } catch (ObjectDisposedException) { } catch (InvalidOperationException) { } }
    protected override void OnFormClosing(FormClosingEventArgs e) { if (running) { e.Cancel = true; core.Cancel = true; } base.OnFormClosing(e); }
    new void Click(object o, EventArgs e) {
        if (running) { core.Cancel = true; return; }
        running = true; go.Text = "Cancel"; core = new Core(); string g = game.Text, d = down.Text;
        core.Log = delegate(string s) { UI(delegate { Say(s); }); }; core.Progress = delegate(int a, int b) { UI(delegate { bar.Maximum = b; bar.Value = a; }); };
        core.Ask = delegate(string s) { bool r = false; UI(delegate { r = MessageBox.Show(this, s, Text, MessageBoxButtons.YesNo, MessageBoxIcon.Warning) == DialogResult.Yes; }); return r; };
        Thread t = new Thread(delegate() { string err = null; try { core.Run(g, d); } catch (Stop x) { err = x.Message; } catch (Exception x) { err = x.ToString(); }
            running = false; UI(delegate { go.Text = "Install"; if (err != null) { Say(""); Say(err); MessageBox.Show(this, err, Text, MessageBoxButtons.OK, MessageBoxIcon.Warning); } }); });
        t.IsBackground = true; t.Start(); }
}

static class Program {
    // For testing: /silent /game=<folder> /downloads=<folder> /log=<file> /backups=<folder>
    [STAThread] static int Main(string[] args) {
        Dictionary<string, string> o = new Dictionary<string, string>(); foreach (string a in args) { string[] p = a.TrimStart('/').Split(new[] { '=' }, 2); o[p[0]] = p.Length > 1 ? p[1] : ""; }
        if (!o.ContainsKey("silent")) { Application.EnableVisualStyles(); Application.Run(new Window()); return 0; }
        using (StreamWriter w = new StreamWriter(o["log"])) { Core c = new Core { OpenBrowser = false, Log = w.WriteLine, Progress = delegate { }, BackupRoot = o["backups"] }; c.Ask = delegate(string s) { w.WriteLine("ASK " + s); return true; };
            try { c.Run(o["game"], o["downloads"]); return 0; } catch (Exception x) { w.WriteLine("FAILED " + x); return 1; } } }
}
