"""Everything the builder trusts from outside: the supported game files and the pinned public downloads (url, sha256 or sha512, size in
bytes). Nothing here comes from the game's text or code, only from hashes of its files."""

# ---- game editions ------------------------------------------------------------------------------------------------------------------
# Relative path (case-insensitive) -> sha256. All files of one edition must match. Add editions here after testing them.
EDITIONS = {
    "Steam (Linux build, the one the port was made from)": {
        "Owlboy.exe": "3b177abee8d2bf4bde0ba13ff3c7355459a91fe7f8bf978c1f373f2a500bcc5d",
        "FNA.dll": "f820ebd7835d8c77a88d715c3251d43324cd1ebcbd6737eabdad21fd435b03e0",
        "GamedevUtility.dll": "8a01f383adcf33f6e21711663520f96bcfdf5fd11791872871ca278ac470d6e3",
        "TimSort.dll": "285edf7cad94f6b8c825785cb9bff5c34881b3def5b84d1e84064f1d41278807",
        "Data/Textures/Pack-header.pak": "de89cff7bc2d03fd68949f6a0b0220c0ff004b75129deab7609b4e6329160da0",
        "Data/Textures/Pack-body.pak": "def867f446dc01cc4754cb2a12ba87a90efa5f9dc8e29a6f5303b16f60fd4ed6",
    },
    # Steam build 26574659 for Windows (checked 2026-12-24). Owlboy.exe has GamedevUtility, TimSort, K4os.Compression.LZ4, SharpFont and
    # System.Memory merged in (ILMerge) and there is no Mono beside it; FNA.dll and the two texture packs are the Linux build's files. The
    # builder splits the decompiled program into the Linux build's folders and gives the decompiler and the translator the public libraries
    # of REFS instead of the game folder's (see docs/builder.md: the generated C++ is the Linux build's, only goto label names differ).
    "Steam (Windows build)": {
        "Owlboy.exe": "919e3a7db7d2255d743133335e521c7c95fc57ead8d8fd3701baef2587935b56",
        "FNA.dll": "f820ebd7835d8c77a88d715c3251d43324cd1ebcbd6737eabdad21fd435b03e0",
        "Steamworks.NET.dll": "9ccedf20dc4b6ca5ac41ba5d201439467297fe92bab47c27251494e1a957d557",
        "GalaxyCSharp.dll": "d8b4405d9924be0cd78d8b0cd2e436ffff57e7578a78a97dc6fa8137958b22b0",
        "Data/Textures/Pack-header.pak": "de89cff7bc2d03fd68949f6a0b0220c0ff004b75129deab7609b4e6329160da0",
        "Data/Textures/Pack-body.pak": "def867f446dc01cc4754cb2a12ba87a90efa5f9dc8e29a6f5303b16f60fd4ed6",
    },
}

# ---- what the merged (Windows) build lacks -------------------------------------------------------------------------------------------
# The class libraries the Linux build ships beside Owlboy.exe, from public downloads: the decompiler and the translator read their
# metadata only (nothing of them goes into the VPK). The nine Mono files are byte for byte the Linux build's (MonoKickstart 6.8.0.123,
# MIT class libraries); K4os.Compression.LZ4 and System.Memory are the Linux build's files too; SharpFont is the NuGet build of the same
# version 4.0.1.200 (other bytes, same C++ out). (url, sha256, size, file inside the .nupkg or None).
_MK = "https://raw.githubusercontent.com/flibitijibibo/MonoKickstart/f6e7e0c45482326aa233c472e114d36a40bd20a9/precompiled/"
_NG = "https://api.nuget.org/v3-flatcontainer/"
REFS = [
    (_MK + "mscorlib.dll", "f3c572c4368aab5bab4ca6bd83d0eecf4027ff153b0149b6b3c3571a59a17984", 4641792, None),
    (_MK + "System.dll", "b186cc07d7dc6dbabf1bf2c268d72223d57ee5228400e3e2acbd428fc03e8cdf", 2615808, None),
    (_MK + "System.Core.dll", "1c8ecd6347d8cbd7b2426a6d70fa13801cba46f1a1ac1060565b633caa56af46", 1087488, None),
    (_MK + "System.Xml.dll", "3cc6358058255df27898684cef88a527f86b471bc4d79e03e0f8dc25ecdf5e39", 3176448, None),
    (_MK + "System.Xml.Linq.dll", "291f5a1e50a73682ecf2ea40747422840c10c8974cd81575b5821acceaf73d52", 137728, None),
    (_MK + "System.Numerics.dll", "9d7feded918a419a44ba265f7434fb43a2560db3763c10479b34155e8aa30d77", 119808, None),
    (_MK + "System.Drawing.dll", "ac8a0902494a1fed2911032d7cca37d8d37954d3b551933d38ad30333c7d05d8", 491008, None),
    (_MK + "System.Runtime.Serialization.dll", "109de79302a2d2a32fba7fa04fc912ed7d0e4e941c813f091d6b505e490eef89", 939008, None),
    (_MK + "System.Data.dll", "a7bafac3416fee9ff71040105a7f7daefd929b9b25db58c94495e5590676d051", 2103296, None),
    (_NG + "k4os.compression.lz4/1.1.11/k4os.compression.lz4.1.1.11.nupkg",
     "177fc526bf452fb494f59a36829e36ac2f1bc074254b5ef587f1e38e21d9eb0f", 109399, "lib/net46/K4os.Compression.LZ4.dll"),
    (_NG + "system.memory/4.5.3/system.memory.4.5.3.nupkg",
     "0af97b45b45b46ef6a2b37910568dabd492c793da3859054595d523e2a545859", 154054, "lib/netstandard2.0/System.Memory.dll"),
    (_NG + "sharpfont/4.0.1/sharpfont.4.0.1.nupkg",
     "bb3817022f7304a0cd93d7f3acb405785f51b8481ce1c35432803f2c45fffd3e", 151532, "lib/net45/SharpFont.dll"),
]
# The game's own files that join REFS (the translator reads all references from one folder).
REFS_FROM_GAME = ["FNA.dll", "Steamworks.NET.dll", "GalaxyCSharp.dll"]
# The Windows build keeps the sound banks in old_xna_version/Content/Sound, and its program prefers that folder when it exists; the Linux
# build has the same files (same bytes) in Data/SoundFNA, where the port looks. Copied there for the Vita: (game file, file under Data).
_BANKS = (["sounds.xgs", "Sound Bank.xsb", "Wave Bank.xwb", "largeSFX.xwb"]
          + ["music%s.xwb" % k for k in ("", "2", "3", "4", "5", "6")] + ["looping%s.xwb" % k for k in ("", "2", "3", "4")])
MOVED_DATA = [("old_xna_version/Content/Sound/" + n, "SoundFNA/" + n) for n in _BANKS]

# ---- downloads ----------------------------------------------------------------------------------------------------------------------
# (url, hash, size in bytes). A 64 hex digit hash is sha256, 128 is sha512.
# VitaSDK: the autobuild snapshot 20261220.1024.1 (hard float, GCC 15.2.0), updated from 20260825.611.1 on 2026-12-22 (newest release; the
# kit, the VPK and check_vpk were rebuilt and pass with it). The sha256 are the digests GitHub shows for the release assets.
_SDK = "https://github.com/vitasdk/autobuilds/releases/download/sdk-snapshot-20261220.1024.1/"
SDK = {
    "linux": (_SDK + "vitasdk-x86_64-linux-gnu-2026-12-20_22-00-28.tar.bz2",
              "6852ccd08c3c95291370670f1d723f455283be5c8109ac16e57b31c0619f87fa", 102852868),
    "windows": (_SDK + "vitasdk-x86_64-w64-mingw32-2026-12-20_22-17-17.tar.bz2",
                "7330391a582ee4b03e3c3c36c5d517fd98dedf1be40b3553951d1db0471fc826", 116635955),
}
# VitaSDK package sdl2 (libSDL2.a sha256 ab262bfcb2466234..., the file the kit's link step reads); the same on both systems.
SDL2 = ("https://github.com/vitasdk/vitasdk-autobuild/releases/download/packages-snapshot-20261221.95.1/sdl2-2.32.8-1-vita.pkg.tar.xz",
        "55022730c2cdda60739f6980636e61a5b0a581674766f26857416123d13a6ee3", 794752)
# .NET 10 runtime (LTS; not the SDK): runs our prebuilt programs. Hashes are the sha512 that Microsoft publishes in
# https://builds.dotnet.microsoft.com/dotnet/release-metadata/10.0/releases.json (10.0.16, 2026-12-08); moved from 9.0.23 (end of life) on 2026-12-22.
_DN = "https://builds.dotnet.microsoft.com/dotnet/Runtime/10.0.16/"
DOTNET = {
    "linux": (_DN + "dotnet-runtime-10.0.16-linux-x64.tar.gz",
              "b4cd850a1a2e35254220372ee825feca202df3f51d869c14e7b98ea348ee125c3bbc4f6fa41270f73041d3a167cac2010f148aa2e3070c7791eeb75ad706265d", 36689690),
    "windows": (_DN + "dotnet-runtime-10.0.16-win-x64.zip",
                "49d59abed15d08c1369a9b8b4441dc472ef95a915d38c0c1090d0b2d6b5fa9e430cf4e6a410629afeab54dac4b3b0d102ebcdc07ae3930f5954dcf8fe0c30858", 36983775),
}
_NJ = "https://github.com/ninja-build/ninja/releases/download/v1.13.2/"
NINJA = {
    "linux": (_NJ + "ninja-linux.zip", "5749cbc4e668273514150a80e387a957f933c6ed3f5f11e03fb30955e2bbead6", 0),
    "windows": (_NJ + "ninja-win.zip", "07fc8261b42b20e71d1720b39068c2e14ffcee6396b76fb7a795fb460b78dc65", 0),
}
# Our own release archives (made by tools/release_kit.sh from a clean commit; the release tag must be v0.1.0-beta, see docs/builder.md). To test
# with local files pass --kit and --pctools. Redo these pins whenever the kit or pctools are rebuilt or the tag changes.
# Where players report problems (the builder's error screen opens it).
ISSUES = "https://github.com/IvandersonBordin/owlboy-vita/issues/new/choose"
KIT = ("https://github.com/IvandersonBordin/owlboy-vita/releases/download/v0.1.0-beta/owlboy-vita-kit.tar.xz",
       "ab72fe970e9941807c5ecd3b1b439b0e00f8dd5e477d00fb23b6b0a54832cfad", 1897244)
PCTOOLS = ("https://github.com/IvandersonBordin/owlboy-vita/releases/download/v0.1.0-beta/owlboy-vita-pctools.tar.xz",
       "a12b5c9f4fcc50a63e1d4a588bebce0cf76509f47dc3e654ae9fadcf9b2b0681", 3756228)
