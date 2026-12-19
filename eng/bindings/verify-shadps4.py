"""Cross-check the optional emulator ABI against a local checkout of the pinned public source.

Only the declarations needed for this comparison reach clang's stdin. No emulator
headers, source fragments or object code are written into the SDK or the report.
"""
from __future__ import annotations

import argparse
import hashlib
import json
import os
from pathlib import Path
import re
import subprocess
from functools import cache

HERE = Path(__file__).resolve().parent
PROFILE = HERE / "shadps4"
REVIEW = json.loads((PROFILE / "review.json").read_text(encoding="utf-8"))
LOCK = json.loads((HERE.parent / "shadps4.lock.json").read_text(encoding="utf-8-sig"))
SDL = "d5af35e3fbb5bb6555ed00e69740d52af2a4e877"
SCANCODES = "9bf52ccfdff797034c492fc480dd9143c478c99afd2adf6d12e6440c47f33977"
BASE = "src/core/libraries/"
IMPLEMENTATIONS = {
    "Audio3d": "audio3d/audio3d.cpp",
    "AudioIn": "audio/audioin.cpp",
    "CommonDialog": "system/commondialog.cpp",
    "ErrorDialog": "ime/error_dialog.cpp",
    "GnmDriver": "gnmdriver/gnmdriver.cpp",
    "Http": "network/http.cpp",
    "ImeDialog": "ime/ime_dialog.cpp",
    "Keyboard": "keyboard/keyboard.cpp",
    "Mouse": "mouse/mouse.cpp",
    "MsgDialog": "system/msgdialog.cpp",
    "Net": "net/net.cpp",
    "Rtc": "rtc/rtc.cpp",
    "SaveData": "save_data/savedata.cpp",
    "SaveDataDialog": "save_data/dialog/savedatadialog.cpp",
    "SystemService": "system/systemservice.cpp",
}
# Each item gives the defining source, type and fields. The left side of
# a=b is our C projection, the right side is the spelling in the source.
RECORDS = {
    "SystemService": [
        ("system/systemservice.h", "OrbisSystemServiceDisplaySafeAreaInfo", "ratio reserved"),
        ("system/systemservice.h", "OrbisSystemServiceEvent", "eventType=event_type param"),
    ],
    "ImeDialog": [
        ("ime/ime_common.h", "OrbisImeColor", "r g b a"),
        ("ime/ime_common.h", "OrbisImeKeycode", "keycode character status type userId=user_id resourceId=resource_id timestamp"),
        ("ime/ime_common.h", "OrbisImePositionAndForm",
         "type posx posy horizontalAlignment=horizontal_alignment verticalAlignment=vertical_alignment width height"),
        ("ime/ime_common.h", "OrbisImeDialogSetting=OrbisImeDialogParam",
         "userId=user_id type supportedLanguages=supported_languages enterLabel=enter_label inputMethod=input_method "
         "filter option maxTextLength=max_text_length inputTextBuffer=input_text_buffer posx posy "
         "horizontalAlignment=horizontal_alignment verticalAlignment=vertical_alignment placeholder title reserved"),
        ("ime/ime_common.h", "OrbisImeSettingsExtended=OrbisImeParamExtended",
         "option colorBase=color_base colorLine=color_line colorTextField=color_text_field colorPreedit=color_preedit "
         "colorButtonDefault=color_button_default colorButtonFunction=color_button_function "
         "colorButtonSymbol=color_button_symbol colorText=color_text colorSpecial=color_special priority "
         "additionalDictionaryPath=additional_dictionary_path extKeyboardFilter=ext_keyboard_filter "
         "disableDevice=disable_device extKeyboardMode=ext_keyboard_mode reserved"),
        ("ime/ime_dialog.h", "OrbisDialogResult=OrbisImeDialogResult", "endstatus reserved"),
    ],
    "Audio3d": [
        ("audio3d/audio3d.h", "OrbisAudio3dOpenParameters",
         "size_this granularity rate max_objects queue_depth buffer_mode padding=_pad num_beds"),
        ("audio3d/audio3d.h", "OrbisAudio3dAttribute", "attribute_id value value_size"),
    ],
    "Http": [
        ("network/http.h", "OrbisHttpUriElement", "opaque scheme username password hostname path query fragment port reserved"),
        ("network/http.h", "OrbisHttpNBEvent", "events eventDetail id userArg"),
    ],
    "Net": [
        ("net/net_types.h", "OrbisNetEtherAddr", "data"),
        ("net/net_types.h", "OrbisNetInAddr", "s_addr=inaddr_addr"),
        ("net/net_types.h", "OrbisNetEpollData", "ptr data_u32 fd data_u64"),
        ("net/net_types.h", "OrbisNetEpollEvent", "events pad ident data"),
        ("net/net_types.h", "OrbisNetMemoryPoolStats", "pool_size max_inuse_size current_inuse_size reserved"),
        ("net/net_types.h", "OrbisNetAddrUnion", "addr addr6"),
        ("net/net_types.h", "OrbisNetResolverAddr", "u af pad"),
        ("net/net_types.h", "OrbisNetResolverInfo", "addrs records recordsv4 pad"),
    ],
    "Rtc": [
        ("rtc/rtc.h", "OrbisRtcTick", "tick"),
        ("rtc/rtc.h", "OrbisRtcDateTime", "year month day hour minute second microsecond"),
    ],
    "Keyboard": [
        ("keyboard/keyboard.h", "OrbisKeyboardData",
         "timestamp reserved=padding unk1 nkeys locks mods keycodes"),
    ],
    "Mouse": [
        ("mouse/mouse.h", "OrbisMouseOpenParam", "flag reserved=reserve"),
        ("mouse/mouse.h", "OrbisMouseData", "timestamp connected buttons x_axis y_axis wheel tilt reserved=reserve"),
    ],
    "SaveData": [
        ("save_data/savedata.h", "OrbisSaveDataDirName", "data"),
        ("save_data/savedata.cpp", "OrbisSaveDataMountPoint", "data"),
        ("save_data/savedata.cpp", "OrbisSaveDataMount2", "userId dirName blocks mountMode reserved=_reserved"),
        ("save_data/savedata.cpp", "OrbisSaveDataMountInfo", "blocks freeBlocks reserved=_reserved"),
        ("save_data/savedata.cpp", "OrbisSaveDataMountResult",
         "mountPoint=mount_point requiredBlocks=required_blocks unused=_unused mountStatus=mount_status reserved=_reserved"),
    ],
}

# Same-width scalar projections in the public headers or C-compatible buffers.
# Keep these field-specific. A general signedness exception would hide drift.
FIELD_PROJECTIONS = {
    ("OrbisSystemServiceEvent", "param"): ("uint8_t[8192]", "char[8192]"),
    ("OrbisMouseData", "connected"): ("uint8_t", "bool"),
    ("OrbisImeDialogSetting", "userId"): ("uint32_t", "int32_t"),
}


def require(ok, message):
    if not ok:
        raise ValueError(message)


def digest(data):
    return hashlib.sha256(data).hexdigest()


def one(pattern, data, label):
    hits = list(re.finditer(pattern, data, re.M))
    require(len(hits) == 1, f"{label}: found {len(hits)} matches")
    return hits[0]


class Sources:
    def __init__(self, repo: Path):
        self.repo = repo
        self.files = {}

    def git(self, *args):
        return subprocess.check_output(["git", "-C", self.repo, *args])

    @cache
    def read(self, path):
        # Ignore working tree edits. Read only blobs that belong to the exact release.
        data = self.git("show", LOCK["commit"] + ":" + path)
        self.files[path] = digest(data)
        return data.decode("utf-8-sig")

    def library(self, name):
        return self.read(BASE + name)

    def preamble(self, scancodes):
        require(LOCK["commit"] == REVIEW["commit"], "shadPS4 release changed")
        require(self.git("rev-parse", LOCK["commit"] + ":externals/sdl3").decode().strip() == SDL,
                "unreviewed SDL version")
        data = scancodes.read_bytes().replace(b"\r\n", b"\n")
        require(digest(data) == SCANCODES and re.search(rb"SDL_SCANCODE_COUNT\s*=\s*512\b", data),
                "recheck the keyboard scratch buffer")
        kinds = self.read("src/common/types.h")
        one(r"^#define PS4_SYSV_ABI __attribute__\(\(sysv_abi\)\)\s*$", kinds, "x64 SysV")
        aliases = []
        for name, c in (("s", "int"), ("u", "uint")):
            for bits in (8, 16, 32, 64):
                alias = f"using {name}{bits} = std::{c}{bits}_t;"
                require(alias in kinds, alias)
                aliases.append(alias.replace("std::", ""))
        require("using OrbisUserServiceUserId = s32;" in self.library("system/userservice.h"), "user ID width")
        require("enum class Error : u32" in self.library("save_data/savedata_error.h"), "save status width")
        require("T data[N]{};" in self.read("src/common/cstring.h"), "save string storage")
        require("i < SDL_SCANCODE_COUNT" in self.library("keyboard/keyboard.cpp"), "keyboard loop")
        return "\n".join(aliases) + """
namespace Libraries::UserService { using OrbisUserServiceUserId = s32; }
namespace std { template<class T, size_t N> struct array { T value[N]; }; }
namespace Common { template<size_t N> struct CString { char value[N]; }; }
using Common::CString;

template<class C, class R> constexpr bool equivalent = __is_same(C, R);
template<class C, class R> constexpr bool equivalent<C*, R*> = equivalent<C, R>;
template<class C, class R> constexpr bool equivalent<const C, const R> = equivalent<C, R>;
template<class C, class R, size_t N> constexpr bool equivalent<C[N], R[N]> = equivalent<C, R>;
template<class C, class R, size_t N> constexpr bool equivalent<C[N], std::array<R,N>> = equivalent<C, R>;
template<size_t N> constexpr bool equivalent<char[N], Common::CString<N>> = true;
template<class C, class R, class... A, class... B>
constexpr bool equivalent<C(A...), R(B...)> = equivalent<C, R> && (equivalent<A, B> && ...);
template<class C, class R> requires __is_enum(C)
constexpr bool equivalent<C, R> = equivalent<__underlying_type(C), R>;
template<class C, class R> requires (__is_enum(R) && !__is_enum(C))
constexpr bool equivalent<C, R> = equivalent<C, __underlying_type(R)>;
"""

    def records(self, module, checks):
        lines = ["namespace Reference {"]
        if module == "SystemService":
            lines.append(one(r"^enum class OrbisSystemServiceEventType \{[^{}]*^\};",
                             self.library("system/systemservice.h"), "event type")[0])
            lines.append("static_assert(__is_same(__underlying_type(OrbisSystemServiceEventType), int));")
        if module == "ImeDialog":
            common = self.library("ime/ime_common.h")
            dialog = self.library("ime/ime_dialog.h")
            lines.extend(["using f32 = float;", "static_assert(sizeof(char16_t) == sizeof(wchar_t));",
                          "struct OrbisImeKeycode;", "#define PS4_SYSV_ABI __attribute__((sysv_abi))"])
            for name in ("OrbisImeType", "OrbisImeLanguage", "OrbisImeEnterLabel", "OrbisImeInputMethod",
                         "OrbisImeOption", "OrbisImeHorizontalAlignment", "OrbisImeVerticalAlignment",
                         "OrbisImePanelPriority", "OrbisImeExtOption", "OrbisImeDisableDevice",
                         "OrbisImePanelType", "OrbisImeKeyboardType", "OrbisImeDialogEndStatus"):
                width = one(rf"^enum class {name} : (u32|u64) \{{", dialog + common, name)[1]
                lines.append(f"using {name} = {width};")
            for callback in ("OrbisImeTextFilter", "OrbisImeExtKeyboardFilter"):
                lines.append(one(rf"^using {callback} = PS4_SYSV_ABI int [^;]*;", common, callback)[0])
            lines.append("namespace Libraries::Rtc { " + one(r"^struct OrbisRtcTick \{[^{}]*^\};",
                         self.library("rtc/rtc.h"), "timestamp")[0] + " }")
            lines.append("namespace Libraries::UserService { using OrbisUserServiceUserId = s32; }")
        if module == "Mouse":
            require("enum class MouseOpenBehaviour : u8" in self.library("mouse/mouse.h"), "mouse behavior")
            lines.append("using MouseOpenBehaviour = u8;")
        if module == "Audio3d":
            for name in ("OrbisAudio3dRate", "OrbisAudio3dBufferMode", "OrbisAudio3dAttributeId",
                         "OrbisAudio3dFormat", "OrbisAudio3dBlocking"):
                for h in ("audio3d/audio3d.h", "audio3d/audio3d_openal.h"):
                    require(f"enum class {name} : u32" in self.library(h), name)
                lines.append(f"using {name} = u32;")
        if module == "SaveData":
            impl = self.library(IMPLEMENTATIONS[module])
            for name in ("OrbisSaveDataMountMode", "OrbisSaveDataMountStatus"):
                require(f"enum class {name} : u32" in impl, name)
                lines.append(f"using {name} = u32;")
            require("using OrbisSaveDataBlocks = u64;" in impl, "save blocks")
            lines.append("using OrbisSaveDataBlocks = u64;")
            for name, text in (("OrbisSaveDataMountPointDataMaxsize", impl),
                               ("OrbisSaveDataDirnameDataMaxsize", self.library("save_data/savedata.h"))):
                lines.append(one(rf"^constexpr (?:int|size_t) {name} = \d+;", text, name)[0])
        projections, assertions = [], []
        if module == "ImeDialog":
            projections.extend([
                "template<> constexpr bool equivalent<wchar_t, char16_t> = true;",
                "using ImeTick = Reference::Libraries::Rtc::OrbisRtcTick;",
                "static_assert(sizeof(OrbisRtcTick) == sizeof(ImeTick) && alignof(OrbisRtcTick) == alignof(ImeTick));",
                "static_assert(__builtin_offsetof(OrbisRtcTick,Ticks) == __builtin_offsetof(ImeTick,tick));",
                "static_assert(__is_same(decltype(OrbisRtcTick::Ticks), decltype(ImeTick::tick)));",
                "template<> constexpr bool equivalent<OrbisRtcTick, ImeTick> = true;",
            ])
        for path, names, fields in RECORDS.get(module, []):
            name, _, original = names.partition("=")
            original = original or name
            text = self.library(path)
            match = one(rf"^(?:struct|union) {original} \{{(?s:.*?)^\}};", text, original)
            if module == "Audio3d":
                require(match[0] in self.library("audio3d/audio3d_openal.h"), "different OpenAL layout " + name)
            lines.append(match[0])
            c, ref = "::" + name, "Reference::" + original
            projections.append(f"template<> constexpr bool equivalent<{c}, {ref}> = true;")
            assertions.append(f"static_assert(sizeof({c}) == sizeof({ref}) && alignof({c}) == alignof({ref}));")
            for item in fields.split():
                a, _, b = item.partition("=")
                b = b or a
                assertions.append(f"static_assert(__builtin_offsetof({c},{a}) == __builtin_offsetof({ref},{b})"
                                  f" && sizeof({c}::{a}) == sizeof({ref}::{b}));")
                if (types := FIELD_PROJECTIONS.get((name, a))):
                    assertions.append(f"static_assert(__is_same(decltype({c}::{a}), {types[0]}) && "
                                      f"__is_same(decltype({ref}::{b}), {types[1]}));")
                else:
                    assertions.append(f"static_assert(equivalent<decltype({c}::{a}), decltype({ref}::{b})>);")
            checks.append({"type": name, "source": path, "fields": len(fields.split())})
        return "\n".join(lines + ["}"] + projections + assertions)

    def declarations(self, module, symbols, checks):
        path = IMPLEMENTATIONS[module]
        source = self.library(path)
        lib = "libkernel" if module == "libkernel" else "libSce" + module
        lines = ["namespace Signatures {"]
        if module == "GnmDriver":
            require("using VAddr = uintptr_t;" in self.read("src/common/types.h"), "GPU address")
            require("using OrbisKernelEqueue = s64;" in self.library("kernel/equeue.h"), "event queue")
            lines.extend(["using VAddr = uintptr_t;", "using OrbisKernelEqueue = s64;"])
        if module == "Audio3d":
            lines.extend(f"using Reference::OrbisAudio3d{x};" for x in ("AttributeId", "Format", "Blocking"))
            for name in ("OrbisAudio3dObjectId", "OrbisAudio3dPortId"):
                alias = f"using {name} = u32;"
                for h in ("audio3d/audio3d.h", "audio3d/audio3d_openal.h"):
                    require(alias in self.library(h), name)
                lines.append(alias)
        if module == "ImeDialog":
            require("enum class Error : u32" in self.library("ime/ime_common.h"), "IME error width")
            require("enum class OrbisImeDialogStatus : u32" in self.library("ime/ime_dialog.h"), "IME status width")
            lines.extend(["using Error = int32_t;", "using OrbisImeDialogStatus = u32;",
                          "using OrbisImeDialogParam = OrbisImeDialogSetting;",
                          "using OrbisImeParamExtended = OrbisImeSettingsExtended;"])
        elif module.endswith("Dialog"):
            common = self.library("system/commondialog.h")
            for name in ("Error", "Status"):
                require(f"enum class {name} : u32" in common, name)
            lines.extend(["using Error = int32_t;", "using Status = u32;"])
        if module == "SaveDataDialog":
            name = "OrbisSaveDataDialogProgressBarTarget"
            require(f"enum class {name} : u32" in self.library("save_data/dialog/savedatadialog_ui.h"), name)
            lines.append(f"using {name} = u32;")
        if module == "Net":
            require("using OrbisNetId = s32;" in self.library("net/net_types.h"), "net IDs")
            lines.append("using OrbisNetId = s32;")
        if module == "Http":
            require("using OrbisHttpEpollHandle = void*;" in self.library("network/http.h"), "HTTP event queue")
            lines.append("using OrbisHttpEpollHandle = void*;")
        assertions = []
        for symbol in symbols:
            require(re.fullmatch(r"sce\w+", symbol), symbol)
            impl = one(rf"^([A-Za-z_][\w :*<>]*) PS4_SYSV_ABI\s+{symbol}\(([^{{}};]*)\)\s*\{{", source, symbol)
            one(rf'LIB_FUNCTION\("[^"]+",\s*"{lib}",\s*\d+,\s*"{lib}",\s*{symbol}\s*\);', source, symbol)
            result, args = impl.groups()
            if module == "Audio3d":
                second = self.library("audio3d/audio3d_openal.cpp")
                other = one(rf"^([A-Za-z_][\w :*<>]*) PS4_SYSV_ABI {symbol}\(([^{{}};]*)\)\s*\{{", second, symbol)
                require(" ".join(impl[0].split()) == " ".join(other[0].split()), "different OpenAL declaration " + symbol)
                one(rf'LIB_FUNCTION\("[^"]+",\s*"{lib}",\s*\d+,\s*"{lib}",\s*{symbol}\s*\);', second, symbol)
            if module == "SaveData" and result == "Error":
                # Preserve the complete 32-bit error code. The C surface returns
                # its signed representation, following OpenOrbis SaveData.h.
                result = "int32_t"
            lines.append(f"{result} {symbol}({args});")
            if symbol == "sceKeyboardReadState":
                # The raw binding requires room for all possible scancodes.
                assertions.append("static_assert(__is_same(decltype(&Signatures::sceKeyboardReadState), "
                                  "s32 (*)(s32, OrbisKeyboardData*)));")
                assertions.append("static_assert(__is_same(decltype(&::sceKeyboardReadState), "
                                  "s32 (*)(s32, OrbisKeyboardReadBuffer*)));")
                assertions.append("static_assert(__is_same(decltype(OrbisKeyboardReadBuffer::state), "
                                  "OrbisKeyboardData));")
            else:
                assertions.append(f"static_assert(__is_same(decltype(&::{symbol}), "
                                  f"decltype(&Signatures::{symbol})));")
            checks.append({"symbol": symbol, "source": path, "line": source.count("\n", 0, impl.start()) + 1})
        return "\n".join(lines + ["}"] + assertions)


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--source", type=Path, required=True)
    ap.add_argument("--scancodes", type=Path, required=True)
    ap.add_argument("--out", type=Path, required=True)
    ap.add_argument("--toolchain", type=Path, default=os.environ.get("OO_PS4_TOOLCHAIN"))
    ap.add_argument("--clang", default="clang++")
    args = ap.parse_args()
    require(args.toolchain, "set OO_PS4_TOOLCHAIN or pass --toolchain")
    require("clang version 18.1.8" in subprocess.check_output([args.clang, "--version"]).decode(), "expected clang 18.1.8")
    src = Sources(args.source)
    aliases = src.preamble(args.scancodes)
    report = {"shadPS4": LOCK["commit"], "sdl": SDL, "scancodesSha256": SCANCODES,
              "sources": src.files, "headers": {}, "functions": [], "layouts": []}
    env = {k: v for k, v in os.environ.items() if k not in ("CPATH", "C_INCLUDE_PATH", "CPLUS_INCLUDE_PATH")}
    for module, symbols in REVIEW["modules"].items():
        header = PROFILE / (module + ".h")
        report["headers"][module] = digest(header.read_bytes().replace(b"\r\n", b"\n"))
        code = "\n".join(["#include <stddef.h>", "#include <stdint.h>", f'#include "{header.name}"',
                          aliases, src.records(module, report["layouts"]),
                          src.declarations(module, symbols, report["functions"])])
        subprocess.run([args.clang, "--target=x86_64-ps4-elf", "-xc++", "-std=gnu++20",
                        "-fsyntax-only", "-nostdinc", "-isystem", args.toolchain / "include",
                        "-I", PROFILE, "-"], input=code.encode(), check=True, env=env, cwd=PROFILE)
    args.out.parent.mkdir(parents=True, exist_ok=True)
    args.out.write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8", newline="\n")
    print(f"PASS shadPS4 source ABI imports={len(report['functions'])} layouts={len(report['layouts'])} "
          f"fields={sum(t['fields'] for t in report['layouts'])}")


if __name__ == "__main__":
    main()
