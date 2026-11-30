using System;
using System.IO;
using System.IO.Compression;
using System.Net;
using System.Security.Cryptography;
using System.Windows.Forms;
using System.Reflection;
using System.Text;

internal static class Fallout2UpuSetup
{
    const string BaseUrl = "https://github.com/mattarilightcha/fallout2-ce/releases/download/ja-1.12/";
    const string UpuUrl = "https://github.com/BGforgeNet/Fallout2_Unofficial_Patch/releases/download/v34/";
    const string Upu = "upu_v34.zip", Japanese = "fallout2-japanese-1.12.zip", Ui = "fallout2-japanese-ui-1.01.zip";

    static string GetZip(string cache, string url, string name, string digest)
    {
        string path = Path.Combine(AppDomain.CurrentDomain.BaseDirectory, name);
        if (!File.Exists(path)) {
            path = Path.Combine(cache, name);
            Console.WriteLine("取得中: " + name);
            using (var client = new WebClient()) {
                client.Headers.Add("User-Agent", "Nettoge-Fallout2-UPU-Setup/0.1.1");
                client.DownloadFile(url + name, path);
            }
        }
        using (var stream = File.OpenRead(path))
        using (var hash = SHA256.Create()) {
            string actual = BitConverter.ToString(hash.ComputeHash(stream)).Replace("-", "");
            if (!String.Equals(actual, digest, StringComparison.OrdinalIgnoreCase))
                throw new InvalidDataException(name + " が配布元のファイルと一致しません。");
        }
        return path;
    }
    static void Extract(ZipArchive zip, string target)
    {
        string root = Path.GetFullPath(target).TrimEnd(Path.DirectorySeparatorChar) + Path.DirectorySeparatorChar;
        foreach (var entry in zip.Entries) {
            string dest = Path.GetFullPath(Path.Combine(root, entry.FullName));
            if (!dest.StartsWith(root, StringComparison.OrdinalIgnoreCase)) throw new InvalidDataException(entry.FullName);
            if (entry.Name.Length == 0) { Directory.CreateDirectory(dest); continue; }
            Directory.CreateDirectory(Path.GetDirectoryName(dest));
            entry.ExtractToFile(dest, true);
        }
    }
    static void Music(string source, string target)
    {
        foreach (string folder in new string[] { @"data\sound\music", @"sound\music" }) {
            string from = Path.Combine(source, folder);
            if (!Directory.Exists(from)) continue;
            foreach (string file in Directory.GetFiles(from, "*.acm")) {
                string dest = Path.Combine(target, @"sound\music", Path.GetFileName(file));
                Directory.CreateDirectory(Path.GetDirectoryName(dest));
                File.Copy(file, dest, true);
            }
        }
    }
    static void Install(string source, string output)
    {
        output = Path.GetFullPath(output);
        if (!File.Exists(Path.Combine(source, "master.dat")) || !File.Exists(Path.Combine(source, "critter.dat")))
            throw new IOException("master.dat と critter.dat がある Fallout 2 フォルダを選んでください。");
        if (Directory.Exists(output) || File.Exists(output)) throw new IOException("作成先は既に存在します: " + output);
        string parent = Path.GetDirectoryName(output);
        if (!Directory.Exists(parent)) throw new DirectoryNotFoundException(parent);
        string stage = Path.Combine(parent, ".fo2-upu-" + Guid.NewGuid().ToString("N"));
        string cache = Path.Combine(stage, "setup-cache");
        Directory.CreateDirectory(cache);
        try {
            ServicePointManager.SecurityProtocol |= SecurityProtocolType.Tls12;
            string upu = GetZip(cache, UpuUrl, Upu, "e11369a3622b1c294a3aa24503e3c3a06fa1af17e407b7769981f4b22402f6c5");
            string jp = GetZip(cache, BaseUrl, Japanese, "cc2e59895194705ea21669be6083b5db1732f63dae3767f6bf4ca631bf393650");
            string ui = GetZip(cache, BaseUrl, Ui, "b72e6de5cf5fe77e776ed2d54ff8d85abf41edeb5d9b404400e5f7efc2d8d60e");
            Console.WriteLine("購入済みのゲームデータをコピーしています。");
            foreach (string name in new string[] { "master.dat", "critter.dat" })
                File.Copy(Path.Combine(source, name), Path.Combine(stage, name));
            Music(source, stage);
            using (var z = ZipFile.OpenRead(jp)) Extract(z, stage);
            using (var z = ZipFile.OpenRead(ui)) Extract(z, stage);
            using (var z = ZipFile.OpenRead(upu)) {
                foreach (string name in new string[] { "mods/upu.dat", "mods/upu.ini", "mods/sfall-mods.ini", "mods/AmmoGlovz.ini", "mods/AmmoYAAM.ini", "mods/f2_res.dat", "gl_ammomod.int", "ddraw.ini", "f2_res.ini" }) {
                    string dest = Path.Combine(stage, name == "gl_ammomod.int" ? "data/scripts/gl_ammomod.int" : name);
                    Directory.CreateDirectory(Path.GetDirectoryName(dest));
                    z.GetEntry(name).ExtractToFile(dest, true);
                }
            }
            // CE 1.12 has no sfall virtual-file seeking for the two optional animation speedups.
            string iniPath = Path.Combine(stage, "mods/upu.ini");
            string ini = File.ReadAllText(iniPath, Encoding.ASCII);
            if (!ini.Contains("goris_derobing_speed=50") || !ini.Contains("critters_walk_faster=1"))
                throw new InvalidDataException("UPU v34 の設定を確認できません。");
            File.WriteAllText(iniPath, ini.Replace("goris_derobing_speed=50", "goris_derobing_speed=0")
                .Replace("critters_walk_faster=1", "critters_walk_faster=0"), Encoding.ASCII);
            File.WriteAllText(Path.Combine(stage, "mods/mods_order.txt"), "upu.dat\r\n", Encoding.ASCII);
            File.WriteAllText(Path.Combine(stage, "fallout2.cfg"),
                "[system]\r\nmaster_dat=master.dat\r\ncritter_dat=critter.dat\r\nmaster_patches=data\r\ncritter_patches=data\r\nf2_res_dat=mods\\f2_res.dat\r\nlanguage=japanese\r\n[preferences]\r\nsubtitles=1\r\n[sound]\r\nmusic_path1=sound\\music\\\r\nmusic_path2=sound\\music\\\r\n[screen]\r\nwindowed=1\r\nresolution_x=640\r\nresolution_y=480\r\n", Encoding.ASCII);
            using (var stream = Assembly.GetExecutingAssembly().GetManifestResourceStream("JapaneseOverlay"))
            using (var z = new ZipArchive(stream, ZipArchiveMode.Read)) Extract(z, stage);
            AnimationUpdate.Apply(stage);
            Directory.Delete(cache, true);
            Directory.Move(stage, output);
        } finally {
            // This private staging directory was just created by this invocation.
            if (Directory.Exists(stage)) Directory.Delete(stage, true);
        }
        Console.WriteLine("導入しました: " + Path.Combine(output, "fallout2-ce.exe"));
    }
    static string SelectFolder(string prompt)
    {
        using (var dialog = new FolderBrowserDialog()) {
            dialog.Description = prompt;
            return dialog.ShowDialog() == DialogResult.OK ? dialog.SelectedPath : null;
        }
    }
    [STAThread]
    static int Main(string[] args)
    {
        try {
            if (args.Length == 2 && args[0] == "--update") {
                AnimationUpdate.Apply(Path.GetFullPath(args[1]));
                Console.WriteLine("UPU版のアニメーションと後日談の字幕を更新しました。");
                return 0;
            }
            if (args.Length == 2) { Install(args[0], args[1]); return 0; }
            if (args.Length != 0) throw new ArgumentException("使い方: Fallout2UpuSetup.exe [ゲームフォルダ 作成先]");
            string source = SelectFolder("新規導入はSteam版 Fallout 2、UPU日本語版の更新は現在遊んでいるUPU版のフォルダを選んでください。");
            if (source == null) return 0;
            if (File.Exists(Path.Combine(source, "mods/upu.dat"))) {
                AnimationUpdate.Apply(source);
                MessageBox.Show("UPU版を更新しました。いつもの fallout2-ce.exe でセーブを再開できます。", "Fallout 2 日本語CE + UPU");
                return 0;
            }
            string parent = SelectFolder("新しい Fallout2-UPU-JA フォルダを作る場所を選んでください。");
            if (parent == null) return 0;
            string output = Path.Combine(parent, "Fallout2-UPU-JA");
            Install(source, output);
            MessageBox.Show("導入しました。次のファイルからニューゲームを始めてください。\n\n" + Path.Combine(output, "fallout2-ce.exe"), "Fallout 2 日本語CE + UPU");
            return 0;
        } catch (Exception e) {
            Console.Error.WriteLine(e.Message);
            if (args.Length == 0) MessageBox.Show(e.Message, "導入できませんでした");
            return 1;
        }
    }
}
