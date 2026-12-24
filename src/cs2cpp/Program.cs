using Cs2Cpp;
// args: survey|gen <output dir> <port dir> <refs dir> <source dir>...
var comp = Loader.Load(args[3], args.Skip(4).ToArray());
if (args[0] == "survey") Survey.Run(comp, args[1]);
else if (args[0] == "stubs") Stubs.Run(comp, args[1], args[2]);
else
{
    var emitter = new Emitter(comp, args[1], args[2]);
    emitter.Run();
    // A warning means that some code was left out or replaced by a placeholder, which would only show in the running game.
    foreach (var w in emitter.Warnings.Distinct().Take(20)) Console.WriteLine("error: " + w);
    if (emitter.Warnings.Count > 0) return 1;
}
return Loader.NewErrors > 0 ? 1 : 0;
