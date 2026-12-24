// Pack-header.pak + Pack-body.pak -> Pack-vita.pak (layout in src/vita/prepack.h). Same job as tools/pack_vita.cpp, in C# so that it runs
// wherever the .NET runtime does (the builder uses this one). Every picture that fits 16 or 256 colours is stored as the palette image the
// console's GPU takes (src/vita/palette.h), LZ4 compressed; the others keep the game's own LZ4 block.
// usage: OwlPack.dll <Data/Textures folder> <output file>
using K4os.Compression.LZ4;

static int Fail(string m, int n = 0) { Console.Error.WriteLine($"OwlPack: {m} {n}"); return 1; }
if (args.Length < 2) return Fail("usage: OwlPack <Data/Textures folder> <output file>");
byte[] h, b;
try { h = File.ReadAllBytes(Path.Combine(args[0], "Pack-header.pak")); b = File.ReadAllBytes(Path.Combine(args[0], "Pack-body.pak")); }
catch (Exception e) { return Fail("cannot read the pack: " + e.Message); }
if (h.Length < 12 || b.Length == 0) return Fail("cannot read the pack");
int at = 8;
bool Num(out int n) { n = 0; if (at + 4 > h.Length) return false; n = BitConverter.ToInt32(h, at); at += 4; return true; }
if (!Num(out int count)) return Fail("short header");
var items = new List<Item>(); var seen = new Dictionary<uint, uint>(); int palette = 0, plain = 0, stored = 0;
int[] L = { 0, 1, 2, 4 };
for (int i = 0; i < count; i++)
{
    if (!Num(out int nameLen) || nameLen < 0 || at + nameLen > h.Length) return Fail("bad name in texture", i);
    at += nameLen;
    if (!Num(out int len) || !Num(out int w) || !Num(out int ht) || !Num(out int start)) return Fail("short header at texture", i);
    if (len < 1) continue;
    if (start < 0 || w <= 0 || ht <= 0 || w > 0xffff || ht > 0xffff || (long)start + len > b.Length) return Fail("bad entry", i);
    byte flag = b[start]; int dl = L[flag >> 6]; uint diff = 0;
    if ((flag & 7) != 0 || len < 1 + dl) return Fail("bad pickle", i);
    for (int k = 0; k < dl; k++) diff |= (uint)b[start + 1 + k] << (8 * k);
    int bodyAt = start + 1 + dl, blen = len - 1 - dl; long raw = blen + (long)diff;
    uint wh = (uint)w << 16 | (uint)ht;
    if (seen.TryGetValue((uint)start, out uint oldWh)) { if (oldWh != wh) return Fail("two sizes for one start", i); continue; }
    seen[(uint)start] = wh;
    var it = new Item { Start = (uint)start, Wh = wh };
    var rgba = new byte[raw];
    if (diff == 0) Array.Copy(b, bodyAt, rgba, 0, raw);
    else if (LZ4Codec.Decode(b, bodyAt, blen, rgba, 0, (int)raw) != raw) return Fail("bad LZ4 block in texture", i);
    int bits = 0; byte[] enc = raw == (long)w * ht * 4 ? PaletteEncode(rgba, w, ht, out bits) : null;
    if (enc != null)
    {   // the palette image, compressed again
        it.Kind = (uint)bits; it.Raw = (uint)enc.Length;
        var tmp = new byte[LZ4Codec.MaximumOutputSize(enc.Length)];
        int n = LZ4Codec.Encode(enc, 0, enc.Length, tmp, 0, tmp.Length, LZ4Level.L12_MAX);
        if (n <= 0 || n >= enc.Length) { it.Payload = enc; stored++; } else { it.Payload = new byte[n]; Array.Copy(tmp, it.Payload, n); }
        palette++;
    }
    else
    {   // keeps the game's block (or the raw bytes when it was stored)
        it.Kind = 0; it.Raw = (uint)raw; it.Payload = new byte[blen]; Array.Copy(b, bodyAt, it.Payload, 0, blen); plain++;
    }
    it.Packed = (uint)it.Payload.Length;
    items.Add(it);
}
items.Sort((x, y) => x.Start.CompareTo(y.Start));
const int HeaderSize = 16, EntrySize = 24;
long total = HeaderSize + (long)items.Count * EntrySize;
foreach (var it in items) { it.Offset = (uint)total; total += it.Payload.Length; }
if (total > 0x7fffffffL) return Fail("file too large");
var o = new byte[total];
void Put(int p, uint v) { BitConverter.TryWriteBytes(new Span<byte>(o, p, 4), v); }
Put(0, 0x564C574F); Put(4, 1); Put(8, (uint)items.Count); Put(12, (uint)total);
for (int i = 0; i < items.Count; i++)
{
    var e = items[i]; int p = HeaderSize + i * EntrySize;
    Put(p, e.Start); Put(p + 4, e.Offset); Put(p + 8, e.Packed); Put(p + 12, e.Raw); Put(p + 16, e.Kind); Put(p + 20, e.Wh);
    Array.Copy(e.Payload, 0, o, e.Offset, e.Payload.Length);
}
try { File.WriteAllBytes(args[1], o); } catch (Exception e) { return Fail("cannot write the output: " + e.Message); }
Console.WriteLine($"{items.Count} textures ({palette} palette, {plain} as the game had them, {stored} palette stored uncompressed), {total} bytes");
return 0;

// Lossless palette images (src/vita/palette.h): 16 or 256 colours (32 bits each), then the pixels, 4 bits (first pixel in the high half) or 8
// bits each, every line on a whole byte. Colours are numbered in order of first appearance. Null when there are more than 256 colours.
static byte[] PaletteEncode(byte[] px, int w, int h, out int bits)
{
    bits = 0; int count = w * h; if (count <= 0) return null;
    var map = new Dictionary<uint, int>(); var colour = new uint[256]; var idx = new byte[count]; int n = 0;
    for (int i = 0; i < count; i++)
    {
        uint c = BitConverter.ToUInt32(px, i * 4);
        if (!map.TryGetValue(c, out int k)) { if (n == 256) return null; colour[n] = c; map[c] = k = n++; }
        idx[i] = (byte)k;
    }
    if (n > 16)
    {
        bits = 8; var r = new byte[1024 + count];
        for (int i = 0; i < 256; i++) BitConverter.TryWriteBytes(new Span<byte>(r, i * 4, 4), colour[i]);
        Array.Copy(idx, 0, r, 1024, count); return r;
    }
    bits = 4; int line = (w + 1) / 2; var o = new byte[64 + line * h];
    for (int i = 0; i < 16; i++) BitConverter.TryWriteBytes(new Span<byte>(o, i * 4, 4), colour[i]);
    int to = 64;
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x += 2) o[to++] = (byte)(idx[y * w + x] << 4 | (x + 1 < w ? idx[y * w + x + 1] : 0));
    return o;
}

class Item { public uint Start, Offset, Packed, Raw, Kind, Wh; public byte[] Payload; }
