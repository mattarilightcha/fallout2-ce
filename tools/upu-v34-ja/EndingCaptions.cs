using System;
using System.Collections.Generic;
using System.IO;
using System.Text;

internal static class EndingCaptions
{
    static readonly string[][] Edits = {
        new[] { "nar_eldr", "彼女は喜んでいるようだった。", "彼女は喜んだ。" },
        new[] { "nar_eldr", "長老は、数か月後、眠りの中で息を引き取った。", "長老は眠りの中で息を引き取った。" },
        new[] { "nar_eldr", "勇敢な行いをVault居住者に語り聞かせている", "勇敢な行いをVaultの住人たちに語り聞かせている" },
        new[] { "nar_bv1", "あなたが新カリフォルニア共和国から取りつけた支援により", "新カリフォルニア共和国の支援を受け" },
        new[] { "nar_sf2a", "エルロノロジストたちは", "科学者たちは" },
        new[] { "nar_sf2b", "エルロノロジストの科学者たちは", "科学者たちは" },
        new[] { "nar_sf2c", "エルロノロジストの科学者たちは", "科学者たちは" }
    };
    static readonly Encoding Utf8 = new UTF8Encoding(false, true);
    // CE 1.12 reads ending captions into a 256-byte line buffer. The numbers
    // label successive captions; the engine computes timing from the text.
    static string FitLines(string text)
    {
        string eol = text.Contains("\r\n") ? "\r\n" : "\n";
        string[] rows = text.Replace("\r\n", "\n").Split('\n');
        if (!Array.Exists(rows, row => Utf8.GetByteCount(row) > 254)) return text;
        var output = new List<string>();
        int number = 0;
        foreach (string row in rows) {
            int colon = row.IndexOf(':');
            if (colon < 0) { output.Add(row); continue; }
            string body = row.Substring(colon + 1);
            while (Utf8.GetByteCount(body) > 246) {
                int limit = 0, byteCount = 0, sentence = 0, phrase = 0;
                while (limit < body.Length) {
                    int next = limit + (Char.IsSurrogatePair(body, limit) ? 2 : 1);
                    byteCount += Utf8.GetByteCount(body.Substring(limit, next - limit));
                    if (byteCount > 235) break;
                    limit = next;
                    char last = body[limit - 1];
                    if (byteCount >= 60 && "。！？".IndexOf(last) >= 0) sentence = limit;
                    if (byteCount >= 60 && "、　 ".IndexOf(last) >= 0) phrase = limit;
                }
                int split = sentence > 0 ? sentence : phrase > 0 ? phrase : limit;
                output.Add((++number).ToString() + ":" + body.Substring(0, split));
                body = body.Substring(split);
            }
            output.Add((++number).ToString() + ":" + body);
        }
        if (number > 50) throw new InvalidDataException("CEの字幕数の上限を超えています。");
        return String.Join(eol, output);
    }
    internal static Dictionary<string,string> Changes(string root)
    {
        var pending = new Dictionary<string,string>();
        foreach (string folder in new[] { "cuts", "cuts_female" }) {
            foreach (string[] edit in Edits) {
                string path = Path.Combine(root, "data", "text", "japanese", folder, edit[0] + ".txt");
                string text;
                if (!pending.TryGetValue(path, out text)) text = Utf8.GetString(File.ReadAllBytes(path));
                if (text.Contains(edit[1])) pending[path] = text.Replace(edit[1], edit[2]);
                else if (!text.Contains(edit[2])) throw new InvalidDataException("日本語字幕に別の変更があります: " + path);
            }
            string dir = Path.Combine(root, "data", "text", "japanese", folder);
            foreach (string path in Directory.GetFiles(dir, "nar*.txt")) {
                string text;
                if (!pending.TryGetValue(path, out text)) text = Utf8.GetString(File.ReadAllBytes(path));
                string fitted = FitLines(text);
                if (fitted != text) pending[path] = fitted;
            }
        }
        return pending;
    }
    internal static void Write(Dictionary<string,string> pending)
    {
        foreach (var edit in pending) {
            string temp = edit.Key + "." + Guid.NewGuid().ToString("N") + ".tmp";
            try {
                File.WriteAllBytes(temp, Utf8.GetBytes(edit.Value));
                File.Replace(temp, edit.Key, null);
            } finally {
                if (File.Exists(temp)) File.Delete(temp);
            }
        }
    }
}
