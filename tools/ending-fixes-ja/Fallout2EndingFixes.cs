using System;
using System.Collections.Generic;
using System.IO;
using System.IO.Compression;
using System.Security.Cryptography;
using System.Text;

// Fallout 2 Steam, Community Engine Japanese 1.12. The user's script is read
// from the installed game. The distribution contains only the edits.
internal static class Fallout2EndingFixes
{
    const string ScriptName = @"scripts\qcfrank.int";
    const string Original = "5e5f6f352f0dadc4a1c29ea9b8db73f050bf73fddb00cc887afdf9d53ea31af5";

    static string Digest(byte[] bytes)
    {
        using (var hash = SHA256.Create())
            return BitConverter.ToString(hash.ComputeHash(bytes)).Replace("-", "").ToLowerInvariant();
    }

    // Return the matching entry from a Fallout 2 DAT2 archive.
    static byte[] ReadScript(string path)
    {
        using (var reader = new BinaryReader(File.OpenRead(path))) {
            var stream = reader.BaseStream;
            stream.Position = stream.Length - 8;
            uint treeSize = reader.ReadUInt32();
            if (reader.ReadUInt32() != stream.Length || treeSize > stream.Length - 8)
                throw new InvalidDataException("DAT を確認できません: " + Path.GetFileName(path));
            stream.Position = stream.Length - 8 - treeSize;
            uint count = reader.ReadUInt32();
            for (uint i = 0; i < count; ++i) {
                int length = reader.ReadInt32();
                if (length < 1 || length > 1024) throw new InvalidDataException("DAT の索引を読めません。");
                string name = Encoding.ASCII.GetString(reader.ReadBytes(length));
                byte compressed = reader.ReadByte();
                uint size = reader.ReadUInt32(), packed = reader.ReadUInt32(), offset = reader.ReadUInt32();
                if (!String.Equals(name, ScriptName, StringComparison.OrdinalIgnoreCase)) continue;
                if (size != 17996 || packed > 17996 || (long)offset + packed > stream.Length - treeSize - 8)
                    throw new InvalidDataException("他の版の終了スクリプトが入っています: " + path);
                stream.Position = offset;
                byte[] data = reader.ReadBytes((int)packed);
                if (compressed == 0) return data;
                if (compressed != 1 || data.Length < 6) throw new InvalidDataException("DAT の圧縮形式を読めません。");
                // DAT2 uses zlib. DeflateStream expects the payload without its header/trailer.
                using (var raw = new MemoryStream(data, 2, data.Length - 6))
                using (var unzip = new DeflateStream(raw, CompressionMode.Decompress))
                using (var decoded = new BinaryReader(unzip)) {
                    byte[] result = decoded.ReadBytes((int)size);
                    if (result.Length != size || unzip.ReadByte() != -1) throw new InvalidDataException("DAT の長さが一致しません。");
                    return result;
                }
            }
        }
        return null;
    }

    // Encode an integer constant for the game's stack interpreter.
    static void Push(List<byte> code, int value)
    {
        code.AddRange(new byte[] { 0xc0, 0x01, (byte)(value >> 24), (byte)(value >> 16), (byte)(value >> 8), (byte)value });
    }

    static void Op(List<byte> code, byte operation) { code.Add(0x80); code.Add(operation); }

    static void EqualsGlobal(List<byte> code, int variable, int value)
    {
        Push(code, variable); Op(code, 0xc5); // global_var
        Push(code, value); Op(code, 0x33);    // ==
    }

    static byte[] Fix(byte[] script)
    {
        if (script == null || Digest(script) != Original)
            throw new InvalidDataException("この版の終了スクリプトには対応していません。");
        byte[] fixedScript = (byte[])script.Clone();
        // Vault City: both the delivery (7) and reward collected (8) complete the quest.
        fixedScript[0x3c91] = 0x36; // >= instead of ==
        // Gecko: the original code has already handled the two meltdown states.
        const int start = 0x3d7c, end = 0x3e10, plant = 82, economy = 158, slide = 417;
        var code = new List<byte>();
        Push(code, 0); // address of the non-optimized branch, filled below
        EqualsGlobal(code, plant, 15); Op(code, 0x2f);
        Push(code, slide); Push(code, 3);
        EqualsGlobal(code, economy, 2); Op(code, 0x39); // 3 for occupation, 4 for alliance
        Op(code, 0xc6); Push(code, end); Op(code, 0x04);
        int repaired = start + code.Count;
        code[4] = (byte)(repaired >> 8); code[5] = (byte)repaired;
        Push(code, end);
        EqualsGlobal(code, plant, 9);  // repaired
        EqualsGlobal(code, plant, 12); Op(code, 0x3f); // reactor disk obtained
        EqualsGlobal(code, plant, 13); Op(code, 0x3f); // disk processed
        Op(code, 0x2f); Push(code, slide); Push(code, 2); Op(code, 0xc6);
        if (code.Count > end - start) throw new InvalidOperationException("Gecko branch too large.");
        while (code.Count < end - start) Op(code, 0x00);
        code.CopyTo(fixedScript, start);
        return fixedScript;
    }

    static void CheckMod(string path)
    {
        bool conflict = Directory.Exists(path) ? File.Exists(Path.Combine(path, ScriptName))
            : File.Exists(path) && ReadScript(path) != null;
        if (conflict) throw new IOException("同じ終了スクリプトを使う MOD が入っています: " + path);
    }

    static int Main(string[] args)
    {
        try {
            if (args.Length > 1 || (args.Length == 1 && args[0] != "--quiet"))
                throw new ArgumentException("Fallout 2 のフォルダに置き、ダブルクリックしてください。");
            Directory.SetCurrentDirectory(AppDomain.CurrentDomain.BaseDirectory);
            if (!File.Exists("fallout2-ce.exe") || !File.Exists("master.dat"))
                throw new IOException("fallout2-ce.exe と master.dat があるフォルダに置いてください。");
            byte[] script = ReadScript("master.dat");
            for (int i = 0; i < 1000; ++i) {
                string patch = String.Format("patch{0:000}.dat", i);
                if (!File.Exists(patch)) break;
                script = ReadScript(patch) ?? script;
            }
            if (Directory.Exists("mods")) {
                string order = Path.Combine("mods", "mods_order.txt");
                if (File.Exists(order)) {
                    foreach (string line in File.ReadAllLines(order)) {
                        string name = line.Trim();
                        if (name.Length > 0 && name.IndexOfAny(new char[] { '#', ';' }) < 0)
                            CheckMod(Path.Combine("mods", name));
                    }
                } else {
                    foreach (string mod in Directory.GetFileSystemEntries("mods", "*.dat")) CheckMod(mod);
                }
            }
            byte[] result = Fix(script);
            string dest = Path.Combine("data", ScriptName);
            if (File.Exists(dest)) {
                if (Digest(File.ReadAllBytes(dest)) != Digest(result))
                    throw new IOException("別の " + dest + " が存在します。導入を中止しました。");
                Console.WriteLine("導入済みです。");
            } else {
                Directory.CreateDirectory(Path.GetDirectoryName(dest));
                string temp = dest + "." + Guid.NewGuid().ToString("N") + ".tmp";
                try {
                    File.WriteAllBytes(temp, result);
                    File.Move(temp, dest);
                } finally { if (File.Exists(temp)) File.Delete(temp); }
                Console.WriteLine("導入しました。fallout2-ce.exe でゲームを起動してください。");
            }
            return 0;
        } catch (Exception e) {
            Console.Error.WriteLine(e.Message);
            return 1;
        } finally {
            if (args.Length == 0 && !Console.IsInputRedirected) {
                Console.WriteLine("Enter キーで閉じます。");
                Console.ReadLine();
            }
        }
    }
}
