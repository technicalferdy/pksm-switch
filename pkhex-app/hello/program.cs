// The smallest possible program, without PKHeX. If this one doesn't start either, the problem is in the runtime and not in PKHeX.
using System.Runtime.InteropServices;
[DllImport("__Internal")] static extern void console_ensure_init();
[DllImport("__Internal")] static extern void console_update();
[DllImport("__Internal")] static extern void pk_wait();
[DllImport("__Internal")] static extern void pk_mark(int step);
if (!OperatingSystem.IsOSPlatform("libnx")) { Console.WriteLine("Hello from a computer"); return; }
pk_mark(1); console_ensure_init(); pk_mark(2);
Console.WriteLine("C# works on this Switch."); Console.WriteLine("Press + to close."); console_update(); pk_mark(3); pk_wait();
