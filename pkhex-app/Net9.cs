// The few things PKHeX uses from .NET 10, for the Switch runtime, which is .NET 9. Added to PKHeX's own project by build.sh.
using System;
using System.Collections.Generic;
namespace PKHeX.Core;
internal static class Net9
{
    public static int IndexOf<T>(this ReadOnlySpan<T> all, T one) where T : struct, Enum
    {
        for (var i = 0; i < all.Length; i++) if (EqualityComparer<T>.Default.Equals(all[i], one)) return i;
        return -1;
    }
    public static bool Contains<T>(this ReadOnlySpan<T> all, T one) where T : struct, Enum => IndexOf(all, one) >= 0;
    public static int IndexOf(this ReadOnlySpan<Type> all, Type one)
    {
        for (var i = 0; i < all.Length; i++) if (all[i] == one) return i;
        return -1;
    }
}
