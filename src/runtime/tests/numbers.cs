// The same calls as numbers.cpp, run with the game's own Mono to get the expected lines.
using System; using System.Collections.Generic; using System.Globalization; using System.Linq;
static class P {
    static void Main() {
        var c = CultureInfo.InvariantCulture;
        float[] f = { 0f, 10f, 100f, -20f, 1f / 3, 0.1f, 1.5f, 123456.7f, 1234567f, 12345678f, 1e7f, 1.5e20f, 1e-4f, 1e-5f, -1.25e-7f, 16777216f, 0.5f, 99.995f, float.NaN, float.PositiveInfinity, float.NegativeInfinity, 2.5f, -0.04f, 0.125f, 59.999f, 3.14159274f, 1e6f, 9999999f };
        foreach (float v in f) Console.WriteLine("f " + v.ToString(c) + " " + v.ToString("F2", c) + " " + v.ToString("0.00", c) + " " + v.ToString("0.#", c) + " " + v.ToString("F0", c) + " " + v.ToString("00.0", c));
        double[] d = { 0, 10, 100, -20, 1.0 / 3, 0.1, 0.125, 0.375, 2.675, 1e15, 1e14, 123456789012345678, 1e-4, 1e-5, 1.0 / 60, 59.995, 999.995, 0.004, 0.005, -0.004, 1e300, double.NaN, Math.PI, 1e16 / 3 };
        foreach (double v in d) Console.WriteLine("d " + v.ToString(c) + " " + v.ToString("F2", c) + " " + v.ToString("0.00", c) + " " + v.ToString("0.#", c) + " " + v.ToString("F0", c) + " " + v.ToString("N1", c));
        var r = new Random(1); // the same numbers as Random in the runtime, checked before
        for (int i = 0; i < 20000; i++) { double v = (r.NextDouble() - 0.5) * Math.Pow(10, r.Next(0, 9)); Console.WriteLine("r " + ((float)v).ToString(c) + " " + v.ToString(c) + " " + v.ToString("F2", c) + " " + ((float)v).ToString("F1", c)); }
        var h = new HashSet<string> { "A", "B", "C" }; h.Remove("A"); h.Remove("B"); h.Remove("C"); h.Add("D"); h.Add("E"); h.Add("F"); Console.WriteLine("h " + string.Join(" ", h.ToArray()));
        h.Remove("E"); h.Remove("D"); h.Add("G"); h.Add("H"); h.Add("I"); Console.WriteLine("h " + string.Join(" ", h.ToArray()));
        double[] ts = { 1f / 60, 1.0 / 60, 0.35, 1.0 / 3, 0.0004, 0.0005, 0.0006, -0.35, -0.0005, 2.5e-4, 12345.6789 };
        foreach (double v in ts) Console.WriteLine("ts " + TimeSpan.FromSeconds(v).Ticks + " " + TimeSpan.FromMilliseconds(v * 1000).Ticks + " " + TimeSpan.FromMinutes(v / 60).Ticks + " " + TimeSpan.FromHours(v / 3600).Ticks + " " + TimeSpan.FromDays(v / 86400).Ticks);
        var r2 = new Random(7);
        for (int i = 0; i < 2000; i++) { long t = (long)(r2.NextDouble() * 1e12); var s = new TimeSpan(t); Console.WriteLine("tt " + t + " " + BitConverter.DoubleToInt64Bits(s.TotalSeconds) + " " + BitConverter.DoubleToInt64Bits(s.TotalMilliseconds) + " " + BitConverter.DoubleToInt64Bits(s.TotalMinutes) + " " + BitConverter.DoubleToInt64Bits(s.TotalHours) + " " + BitConverter.DoubleToInt64Bits(s.TotalDays)); }
        int[] dv = { 7, -7, int.MinValue, int.MaxValue, 0 }; int[] dd = { 2, -2, -1, 0, 3 };
        foreach (int x in dv) foreach (int y in dd) { string dq, dm; try { dq = (x / y).ToString(); } catch (Exception e) { dq = e.GetType().Name; } try { dm = (x % y).ToString(); } catch (Exception e) { dm = e.GetType().Name; } Console.WriteLine("dv " + x + " " + y + " " + dq + " " + dm); }
        var l = new List<object> { "a", 1, "bb" }; int calls = 0;
        IEnumerable<string> q = l.OfType<string>().Where(s => { calls++; return s.Length < 3; }).Select(s => s + s); Console.WriteLine("q " + calls);
        l.Add("c"); l.Add("ddd"); Console.WriteLine("q " + string.Join(" ", q.ToArray()) + " " + calls); l.RemoveAt(0); Console.WriteLine("q " + string.Join(" ", q.ToArray()) + " " + calls + " " + q.First() + " " + calls + " " + q.Count());
    }
}
