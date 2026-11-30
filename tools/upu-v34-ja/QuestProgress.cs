using System;
using System.Collections.Generic;
using System.IO;
using System.Text;

internal static class QuestProgress
{
    internal const string Archive = "upu-ja-quests.dat";
    const string Bill = @"scripts\hcoutfit.int";
    const string Enlightened = @"scripts\scenlone.int";
    const string Gecko = @"scripts\gecksetl.int";
    const string PreviousArchiveHash = "7b02d97f2decdb05a9fda461ae88623e9d0d1a991d10231367d4691cb02a5a8b";

    static void Copy(List<byte> dst, byte[] src, int start, int end)
    {
        for (int i = start; i < end; ++i) dst.Add(src[i]);
    }
    static void Word(List<byte> code, int number)
    {
        code.Add((byte)(number >> 8)); code.Add((byte)number);
    }
    static void Push(List<byte> code, int value)
    {
        Word(code, 0xC001); Word(code, value >> 16); Word(code, value);
    }
    static void Address(List<byte> code, int position, int target)
    {
        for (int i = 0; i < 4; ++i) code[position+i] = (byte)(target >> (24 - 8*i));
    }
    static byte[] Fix(string name, byte[] original)
    {
        if (name == Gecko) return FixHaroldDesk(original);
        // Offsets below refer exclusively to the verified UPU v34 archive.
        var code = new List<byte>(original);
        bool bill = name == Bill;
        if (original.Length != (bill ? 12400 : 17134)) throw new InvalidDataException(name);
        // Redirect the procedure's body address, keeping its number and every save variable.
        Address(code, 46 + 24*(bill ? 25 : 46) + 16, original.Length);
        if (bill) {
            Copy(code, original, 0x280c, 0x281c); // Node012, ordinary repeat greeting
            int start = code.Count;
            Copy(code, original, 0x1cfc, 0x1d84); // first-visit INT 1 and INT 2-3 choices
            Address(code, start+2, start+0x1d36-0x1cfc);
            Address(code, start+0x1d36-0x1cfc+2, start+0x1d84-0x1cfc);
            Push(code, 0x281c); Word(code, 0x8004); // resume existing INT 4+ choices
        } else {
            Copy(code, original, 0x3ca2, 0x3ca4); // Node036, scanned, daytime, non-hostile
            Push(code, 0x3ca4); // original greeting if no active assignment
            Copy(code, original, 0x3aae, 0x3abe); // test Merk's assignment flag
            Push(code, 486); Word(code, 0x80c5); // quest journal state
            Push(code, 1); Word(code, 0x8033); Word(code, 0x803e); Word(code, 0x802f);
            Copy(code, original, 0x1d8a, 0x1da8); // start dialogue
            Push(code, 514); Push(code, 212); Word(code, 0x811e); // post-scan greeting
            Copy(code, original, 0x3ac0, 0x3ae0); // existing warning response and callback
            Copy(code, original, 0x3b20, 0x3b40); // existing goodbye
            Copy(code, original, 0x1dc0, 0x1dc4); // finish and close dialogue
            Push(code, 0x3cbc); Word(code, 0x8004); // original return sequence
        }
        return code.ToArray();
    }

    // The only targeted container is Harold's desk on the Gecko settlement map.
    static void Desk(List<byte> code)
    {
        Push(code, 16106); Push(code, 0); Push(code, 66); Word(code, 0x80A7);
    }
    static void DeskItem(List<byte> code, int pid)
    {
        Desk(code); Push(code, pid); Word(code, 0x810D);
    }
    static int Destination(List<byte> code)
    {
        int operand = code.Count + 2;
        Push(code, 0);
        return operand;
    }
    static byte[] FixHaroldDesk(byte[] original)
    {
        if (original.Length != 12132) throw new InvalidDataException(Gecko);
        var code = new List<byte>(original);
        // Persistent per-save sfall integer key, ASCII "JGY1".
        const int supplied = 0x4a475931;
        foreach (int proc in new[] { 2, 3 }) {
            int entry = proc == 2 ? 0x306 : 0x2b4e;
            if (original[entry] != 0x80 || original[entry + 1] != 0x2b)
                throw new InvalidDataException(Gecko);
            Address(code, 46 + 24 * proc + 16, code.Count);
            Word(code, 0x802b); // same procedure frame as the original entry
            Push(code, entry+2); Push(code, supplied); Word(code, 0x819e); Word(code, 0x8045); Word(code, 0x802f);
            // CE forbids creating items while it is restoring a saved map.
            Push(code, entry+2); Push(code, 22); Push(code, 0); Word(code, 0x810b); Word(code, 0x8045); Word(code, 0x802f);
            Push(code, entry+2); Desk(code); Word(code, 0x802f);
            int alreadyStocked = Destination(code);
            DeskItem(code, 223); Word(code, 0x8045); Word(code, 0x802f);
            Desk(code); Push(code, 223); Push(code, 16106); Push(code, 0); Push(code, -1);
            Word(code, 0x80b7); Word(code, 0x80d8);
            Address(code, alreadyStocked, code.Count);
            Push(code, entry+2); DeskItem(code, 223); Word(code, 0x802f);
            // Old saves may already have removed the incorrect card from this desk.
            int nothingToRemove = Destination(code);
            DeskItem(code, 305); Word(code, 0x802f);
            DeskItem(code, 305); Push(code, 1); Word(code, 0x8144); Word(code, 0x801a);
            Address(code, nothingToRemove, code.Count);
            Push(code, supplied); Push(code, 1); Word(code, 0x819d);
            Push(code, entry+2); Word(code, 0x8004);
        }
        return code.ToArray();
    }
    internal static void InstallArchive(string root)
    {
        string mods = Path.Combine(root, "mods");
        var scripts = new SortedDictionary<string, byte[]>(StringComparer.Ordinal);
        // Caller checked the hash of this entire archive and holds the update lock.
        using (var r = new BinaryReader(File.OpenRead(Path.Combine(mods, "upu.dat")))) {
            var stream = r.BaseStream;
            stream.Position = stream.Length - 8;
            long tree = stream.Length - 8 - r.ReadUInt32();
            stream.Position = tree;
            uint count = r.ReadUInt32();
            for (uint i = 0; i < count; ++i) {
                int n = r.ReadInt32();
                string name = Encoding.ASCII.GetString(r.ReadBytes(n)).ToLowerInvariant();
                byte comp = r.ReadByte();
                uint size = r.ReadUInt32(), packed = r.ReadUInt32(), offset = r.ReadUInt32();
                if (name != Bill && name != Enlightened && name != Gecko) continue;
                if (File.Exists(Path.Combine(root, "data", name)))
                    throw new IOException("同じ会話を変更する追加スクリプトがあります: " + name);
                long next = stream.Position;
                scripts.Add(name, Fix(name, AnimationUpdate.ReadEntry(r, tree, size, packed, offset, comp)));
                stream.Position = next;
            }
        }
        if (scripts.Count != 3) throw new InvalidDataException("UPUの対象クエストを確認できません。");
        string dest = Path.Combine(mods, Archive);
        string temp = dest + "." + Guid.NewGuid().ToString("N") + ".tmp";
        try {
            AnimationUpdate.WriteArchive(scripts,temp);
            if (File.Exists(dest)) {
                string installed = AnimationUpdate.Hash(dest);
                if (installed == PreviousArchiveHash) File.Replace(temp, dest, null);
                else if (installed != AnimationUpdate.Hash(temp))
                    throw new IOException(Archive + " に別の内容があります。");
            } else File.Move(temp,dest);
        } finally {
            if (File.Exists(temp)) File.Delete(temp);
        }
    }
}
