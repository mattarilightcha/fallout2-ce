using System;
using System.Collections.Generic;
using System.IO;
using System.IO.Compression;
using System.Security.Cryptography;
using System.Text;

internal static class AnimationUpdate
{
    internal const string Archive = "upu-ja-animations.dat";
    const string UpuHash = "6e090e792ba67f5a60bcdaecdcf26e3f67b32b58cccac67d87ccf8cf6f538b70";
    const string JapaneseCeHash = "a9fbc4ca3b2bd56bf116fde8b0b40ab66d610172bbf82d8cf38d5ed51148a4e9";

    // The UPU v34 walking list identifies a critter and the weapon it has equipped.
    const string Walk = "marobta marobtl marobtm navgula navguld navgulh navguli nfasiaa nflynna nfnicea " +
        "nmasiaa nmbonca nmboncj nmboxxa nmboxxe nmbrsra nmbrsrj nmcoppa nmcopph nmcoppi nmcoppj " +
        "nmcoppk nmfatta nmfattd nmfatth nmfattj nmganga nmgangd nmgangh nmgangi nmgangj nmgangk " +
        "nmlabba nmlabbh nmmexia nmmexid nmmexih nmmexii nmmexij nmmyrna nmmyrnd nmmyrnh nmnicea " +
        "nmniceh nmnicei nmoldda nmolddh nmolddj nmrgnga nmrgngd nmrgngh nmrgngi nmrgngj nmrgngk";

    internal static string Hash(string path)
    {
        using (var s = File.OpenRead(path))
        using (var hash = SHA256.Create())
            return BitConverter.ToString(hash.ComputeHash(s)).Replace("-", "").ToLowerInvariant();
    }
    static int ReadWord(byte[] bytes, int offset)
    {
        return (bytes[offset] << 8) | bytes[offset + 1];
    }
    internal static byte[] ReadEntry(BinaryReader reader, long tree, uint size, uint packed, uint offset, byte compression)
    {
        if (size < 62 || size > 16 * 1024 * 1024 || packed > 16 * 1024 * 1024 ||
            (long)offset + packed > tree || compression > 1)
            throw new InvalidDataException("DATのファイル索引を読めません。");
        reader.BaseStream.Position = offset;
        byte[] bytes = reader.ReadBytes((int)packed);
        if (compression == 0 && bytes.Length == size) return bytes;
        if (compression != 1 || bytes.Length < 6) throw new InvalidDataException("DATの圧縮データの長さを確認できません。");
        using (var buffer = new MemoryStream(bytes, 2, bytes.Length - 6, false))
        using (var inflate = new DeflateStream(buffer, CompressionMode.Decompress))
        using (var decoded = new BinaryReader(inflate)) {
            byte[] result = decoded.ReadBytes((int)size);
            if (result.Length != size || inflate.ReadByte() != -1) throw new InvalidDataException("DATの圧縮データを展開できません。");
            return result;
        }
    }
    static void Build(string critter, string path)
    {
        var targets = new Dictionary<string, bool>(StringComparer.OrdinalIgnoreCase);
        foreach (var stem in Walk.Split(' ')) targets.Add(@"art\critters\" + stem + "b.frm", false);
        foreach (var stem in new[] { "madethag", "marobeag" }) targets.Add(@"art\critters\" + stem + ".frm", true);
        var edited = new SortedDictionary<string, byte[]>(StringComparer.Ordinal);
        using (var reader = new BinaryReader(File.OpenRead(critter))) {
            var stream = reader.BaseStream;
            stream.Position = stream.Length - 8;
            long tree = stream.Length - 8 - reader.ReadUInt32();
            if (tree < 0 || reader.ReadUInt32() != stream.Length) throw new InvalidDataException("critter.dat を読めません。");
            stream.Position = tree;
            uint entries = reader.ReadUInt32();
            for (uint i = 0; i < entries; ++i) {
                int length = reader.ReadInt32();
                if (length < 1 || length > 1024 || stream.Position + length + 13 > stream.Length - 8)
                    throw new InvalidDataException("critter.dat の索引が壊れています。");
                string name = Encoding.ASCII.GetString(reader.ReadBytes(length)).ToLowerInvariant();
                byte compression = reader.ReadByte();
                uint size = reader.ReadUInt32(), packed = reader.ReadUInt32(), offset = reader.ReadUInt32();
                bool robe;
                if (!targets.TryGetValue(name, out robe)) continue;
                targets.Remove(name);
                long next = stream.Position;
                byte[] frm = ReadEntry(reader, tree, size, packed, offset, compression);
                stream.Position = next;
                if (frm[0] != 0 || frm[1] != 0 || frm[2] != 0 || frm[3] != 4) throw new InvalidDataException(name);
                int frames = ReadWord(frm, 8);
                if (frames < (robe ? 25 : 9)) continue;
                int fps = robe ? 50 : frames;
                if (fps == ReadWord(frm, 4)) continue;
                frm[4] = (byte)(fps >> 8);
                frm[5] = (byte)fps;
                edited.Add(name, frm);
            }
        }
        if (targets.Count > 0) throw new InvalidDataException("対応するSteam版のアニメーションを確認できません。");
        WriteArchive(edited, path);
    }
    internal static void WriteArchive(SortedDictionary<string, byte[]> edited, string path)
    {
        using (var writer = new BinaryWriter(new FileStream(path, FileMode.CreateNew, FileAccess.Write, FileShare.None))) {
            foreach (var item in edited) writer.Write(item.Value);
            int directory = checked((int)writer.BaseStream.Position);
            writer.Write(edited.Count);
            int offset = 0;
            foreach (var item in edited) {
                byte[] name = Encoding.ASCII.GetBytes(item.Key);
                int size = item.Value.Length;
                writer.Write(name.Length); writer.Write(name); writer.Write((byte)0);
                writer.Write(size); writer.Write(size); writer.Write(offset);
                offset += size;
            }
            int footer = checked((int)writer.BaseStream.Position);
            writer.Write(footer - directory); writer.Write(footer + 8);
        }
    }
    internal static void Apply(string root)
    {
        string mods = Path.Combine(root, "mods");
        string order = Path.Combine(mods, "mods_order.txt");
        if (Hash(Path.Combine(root, "fallout2-ce.exe")) != JapaneseCeHash || Hash(Path.Combine(mods, "upu.dat")) != UpuHash)
            throw new InvalidDataException("UPU v34 日本語CE 1.12 のフォルダを選んでください。");
        string ini = File.ReadAllText(Path.Combine(mods, "upu.ini"));
        if (!ini.Contains("goris_derobing_speed=0") || !ini.Contains("critters_walk_faster=0"))
            throw new InvalidDataException("この更新は日本語セットアップのUPU設定に対応します。");
        string dest = Path.Combine(mods, Archive);
        string tmp = Path.Combine(mods, ".upu-ja-" + Guid.NewGuid().ToString("N"));
        using (var guard = new FileStream(Path.Combine(mods, ".upu-ja-update.lock"), FileMode.OpenOrCreate,
            FileAccess.ReadWrite, FileShare.None, 1, FileOptions.DeleteOnClose)) {
            try {
                var captions = EndingCaptions.Changes(root);
                var utf8 = new UTF8Encoding(false, true);
                string text = File.ReadAllText(order, utf8);
                string eol = text.Contains("\r\n") ? "\r\n" : "\n";
                var lines = new List<string>(text.Replace("\r\n", "\n").Split('\n'));
                int upu = lines.FindIndex(s => String.Equals(s.Trim(), "upu.dat", StringComparison.OrdinalIgnoreCase));
                if (upu < 0) throw new InvalidDataException("mods_order.txt で upu.dat が有効になっていません。");
                Build(Path.Combine(root, "critter.dat"), tmp);
                if (File.Exists(dest)) {
                    if (Hash(dest) != Hash(tmp)) throw new IOException(Archive + " に別の内容のファイルがあります。");
                } else File.Move(tmp, dest);
                QuestProgress.InstallArchive(root);
                bool addArt = !lines.Exists(s => String.Equals(s.Trim(), Archive, StringComparison.OrdinalIgnoreCase));
                bool addQuests = !lines.Exists(s => String.Equals(s.Trim(), QuestProgress.Archive, StringComparison.OrdinalIgnoreCase));
                if (addArt)
                    lines.Insert(upu + 1, Archive);
                if (addQuests)
                    lines.Insert(upu + 1, QuestProgress.Archive);
                if (addArt || addQuests) {
                    File.WriteAllText(tmp + ".txt", String.Join(eol, lines), utf8);
                    File.Replace(tmp + ".txt", order, null);
                }
                EndingCaptions.Write(captions);
            } finally {
                if (File.Exists(tmp)) File.Delete(tmp);
                if (File.Exists(tmp + ".txt")) File.Delete(tmp + ".txt");
            }
        }
    }
}
