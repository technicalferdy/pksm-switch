// PKHeX inside PKSM-NX. engine.c runs Main once, and then Handle for every request. The requests are the ones a computer would get: see checker/Engine.cs. GPLv3, like PKHeX.
using System;
using System.IO;
using System.Runtime.InteropServices;
using PKHeX.Core;

static unsafe class Built
{
    [DllImport("__Internal")] static extern int pk_asked(byte* to);
    [DllImport("__Internal")] static extern void pk_answer(byte* from, int size);
    static int Main(string[] args)
    {
        AppContext.SetSwitch("System.Runtime.CompilerServices.RuntimeFeature.IsDynamicCodeSupported", false); // nothing can write new code while it runs on the Switch
        Console.SetOut(TextWriter.Null); Fixer.Setup();
        if (args.Length > 5) Handle(); // never; it keeps Handle from being cut away as unused
        return 7;
    }
    static void Handle()
    {
        var d = new byte[pk_asked(null)]; fixed (byte* p = d) pk_asked(p);
        var s = new Both(d); Engine.Serve(s); var a = s.Answer.ToArray();
        fixed (byte* p = a) pk_answer(p, a.Length);
    }
}
sealed class Both(byte[] ask) : MemoryStream(ask) // reads the request, and keeps the answer apart
{
    public readonly MemoryStream Answer = new();
    public override void Write(byte[] b, int at, int n) => Answer.Write(b, at, n);
    public override void Write(ReadOnlySpan<byte> b) => Answer.Write(b);
}
