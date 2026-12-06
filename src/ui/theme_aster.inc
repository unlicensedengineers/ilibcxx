R"aster(
// Aster, the InstantOS look (plans/aster.md; Figma "Untitled", Page 1).
//
// Every colour the desktop and the base programs draw is a variable here.
// A value is "#rrggbb", "#rrggbbaa", the name of a palette colour or of
// another token, optionally with "@NN" after it: that colour at NN% opacity
// ("ink@8"). Tokens may name tokens; "tokens" holds the ones both modes
// share, "modes" what differs. To change a colour for yourself, put it in
// ~/.config/theme.json instead of editing this file:
//
//   { "mode": "dark", "palette": { "violet": "#147d83" }, "tokens": { "kind/folder": "amber" } }
//
// Its source is the UI library's src/ui/theme_aster.inc, compiled in as the
// fallback; CMake writes it to /System/Themes/Aster.json.
{
    "name": "Aster",

    "palette": {
        "paper": "#f6f7fb",
        "white": "#ffffff",
        "black": "#000000",
        "mist": "#eaecf5",
        "line": "#d9dce9",
        "lineStrong": "#858aa0",
        "ink": "#202337",
        "muted": "#62677e",
        "faint": "#9a9eb3",
        "violet": "#6249d8",
        "violetSoft": "#eae5ff",
        "violetHover": "#5138c7",
        "violetPress": "#4129ad",
        "green": "#217457",
        "greenSoft": "#ddf4e9",
        "amber": "#8a550e",
        "amberSoft": "#fff0d6",
        "red": "#b4374c",
        "redSoft": "#fce4e9",
        "blue": "#325cbd",
        "blueSoft": "#e4edff",
        "teal": "#147d83",
        "peach": "#f3b7a5",
        "closeRed": "#e5484d",
        "shadowInk": "#1a1440",

        "night": "#171923",
        "nightSurface": "#232634",
        "nightRaised": "#2e3243",
        "nightLine": "#42465b",
        "nightControl": "#7a7f96",
        "nightText": "#f0f0fa",
        "nightMuted": "#b2b5cb",
        "nightFaint": "#6f7389",
        "lavender": "#bba9ff",
        "lavenderHover": "#cbbdff",
        "lavenderPress": "#a993f5",
        "lavenderSoft": "#3c315e",
        "mint": "#8fdcb8",
        "honey": "#f0c27a",
        "rose": "#ff9fb0",
        "sky": "#9fb8ff",
        "aqua": "#7fd4d9",

        "lilacLight": "#e3e0f7",
        "lilac": "#c0b3ec",
        "periwinkle": "#8b8bd5",
        "lilacArc": "#b1a2df",
        "lilacFold": "#d2c7ee"
    },

    "modes": {
        "light": {
            "bg/canvas": "paper",
            "bg/surface": "white",
            "bg/subtle": "mist",
            "border/default": "line",
            "border/control": "lineStrong",
            "text/primary": "ink",
            "text/secondary": "muted",
            "text/disabled": "faint",
            "accent/primary": "violet",
            "accent/hover": "violetHover",
            "accent/pressed": "violetPress",
            "accent/soft": "violetSoft",
            "accent/on-primary": "white",
            "status/success": "green",
            "status/success-bg": "greenSoft",
            "status/warning": "amber",
            "status/warning-bg": "amberSoft",
            "status/danger": "red",
            "status/danger-bg": "redSoft",
            "status/info": "blue",
            "status/info-bg": "blueSoft",

            "shadow": "shadowInk",
            "tooltip/bg": "ink",
            "tooltip/text": "white",
            "scrim": "ink@32",
            "scrollbar/thumb": "lineStrong@45",
            "scrollbar/thumb-hover": "lineStrong@75",
            "editor/find": "amberSoft",

            "syntax/keyword": "violet",
            "syntax/type": "teal",
            "syntax/string": "green",
            "syntax/number": "amber",
            "syntax/comment": "lineStrong",
            "syntax/preproc": "blue",
            "syntax/function": "ink",

            "terminal/bg": "white",
            "terminal/fg": "ink",
            "terminal/cursor": "violet",
            "terminal/0": "#383a42", "terminal/1": "#e45649", "terminal/2": "#50a14f", "terminal/3": "#c18401",
            "terminal/4": "#0184bc", "terminal/5": "#a626a4", "terminal/6": "#0997b3", "terminal/7": "#a0a1a7",
            "terminal/8": "#4f525d", "terminal/9": "#df6c75", "terminal/10": "#3e953a", "terminal/11": "#b68300",
            "terminal/12": "#3d8fd9", "terminal/13": "#b05ac6", "terminal/14": "#2a9db0", "terminal/15": "#202337"
        },
        "dark": {
            "bg/canvas": "night",
            "bg/surface": "nightSurface",
            "bg/subtle": "nightRaised",
            "border/default": "nightLine",
            "border/control": "nightControl",
            "text/primary": "nightText",
            "text/secondary": "nightMuted",
            "text/disabled": "nightFaint",
            "accent/primary": "lavender",
            "accent/hover": "lavenderHover",
            "accent/pressed": "lavenderPress",
            "accent/soft": "lavenderSoft",
            "accent/on-primary": "ink",
            "status/success": "greenSoft",
            "status/success-bg": "green",
            "status/warning": "amberSoft",
            "status/warning-bg": "amber",
            "status/danger": "redSoft",
            "status/danger-bg": "red",
            "status/info": "blueSoft",
            "status/info-bg": "blue",

            "shadow": "black",
            "tooltip/bg": "nightRaised",
            "tooltip/text": "nightText",
            "scrim": "black@50",
            "scrollbar/thumb": "nightControl@50",
            "scrollbar/thumb-hover": "nightControl@80",
            "editor/find": "amber@60",

            "syntax/keyword": "lavender",
            "syntax/type": "aqua",
            "syntax/string": "mint",
            "syntax/number": "honey",
            "syntax/comment": "nightFaint",
            "syntax/preproc": "sky",
            "syntax/function": "nightText",

            "terminal/bg": "night",
            "terminal/fg": "nightText",
            "terminal/cursor": "lavender",
            "terminal/0": "#101010", "terminal/1": "#cc5555", "terminal/2": "#66bb66", "terminal/3": "#cccc66",
            "terminal/4": "#5588cc", "terminal/5": "#bb66bb", "terminal/6": "#66bbbb", "terminal/7": "#d7f2e6",
            "terminal/8": "#505050", "terminal/9": "#ef798a", "terminal/10": "#85d39a", "terminal/11": "#f2c14e",
            "terminal/12": "#3ba4d8", "terminal/13": "#c98ad8", "terminal/14": "#66cccc", "terminal/15": "#ffffff"
        }
    },

    // The accent colours Settings › Colors offers ("accent": "teal" in
    // ~/.config/theme.json): each sets the accent tokens per mode, after the
    // mode's own. The first is the default. Light primaries keep 4.5:1 with
    // white text on them, dark ones with ink.
    "accents": {
        "violet": {
            "name": "Violet",
            "light": { "accent/primary": "violet", "accent/hover": "violetHover", "accent/pressed": "violetPress", "accent/soft": "violetSoft" },
            "dark": { "accent/primary": "lavender", "accent/hover": "lavenderHover", "accent/pressed": "lavenderPress", "accent/soft": "lavenderSoft" }
        },
        "blue": {
            "name": "Blue",
            "light": { "accent/primary": "#2f5fd0", "accent/hover": "#2650b8", "accent/pressed": "#1e429c", "accent/soft": "#e2ebff" },
            "dark": { "accent/primary": "#9fb8ff", "accent/hover": "#b4c8ff", "accent/pressed": "#8aa5f5", "accent/soft": "#2a3760" }
        },
        "teal": {
            "name": "Teal",
            "light": { "accent/primary": "#0e7177", "accent/hover": "#0b6065", "accent/pressed": "#084f53", "accent/soft": "#ddf4f3" },
            "dark": { "accent/primary": "#7fd4d9", "accent/hover": "#99dee2", "accent/pressed": "#66c4ca", "accent/soft": "#1f4547" }
        },
        "green": {
            "name": "Green",
            "light": { "accent/primary": "#217a4f", "accent/hover": "#1b6843", "accent/pressed": "#155637", "accent/soft": "#dcf3e6" },
            "dark": { "accent/primary": "#8fdcb8", "accent/hover": "#a7e5c8", "accent/pressed": "#76cfa5", "accent/soft": "#1f4434" }
        },
        "orange": {
            "name": "Orange",
            "light": { "accent/primary": "#a64b0c", "accent/hover": "#90410a", "accent/pressed": "#7a3708", "accent/soft": "#fdebdd" },
            "dark": { "accent/primary": "#f6b27a", "accent/hover": "#f8c296", "accent/pressed": "#ee9f5e", "accent/soft": "#4d3320" }
        },
        "rose": {
            "name": "Rose",
            "light": { "accent/primary": "#b62e58", "accent/hover": "#9e284c", "accent/pressed": "#862140", "accent/soft": "#fde6ed" },
            "dark": { "accent/primary": "#ff9fb0", "accent/hover": "#ffb5c2", "accent/pressed": "#f5879b", "accent/soft": "#55283a" }
        },
        "graphite": {
            "name": "Graphite",
            "light": { "accent/primary": "#4a5068", "accent/hover": "#3d4258", "accent/pressed": "#313548", "accent/soft": "#e6e8f0" },
            "dark": { "accent/primary": "#c3c7d6", "accent/hover": "#d2d5e1", "accent/pressed": "#b0b5c7", "accent/soft": "#3a3e50" }
        }
    },

    // What the controls and the desktop use, in terms of the tokens above.
    "tokens": {
        "window": "bg/surface",
        "panel": "bg/canvas",
        "field": "bg/canvas",
        "divider": "border/default",
        "text/unfocused": "text/secondary",

        "control/hover": "bg/subtle",
        "control/pressed": "border/default",
        "selection": "accent/soft",
        "selection/text": "text/primary",
        "selection/marker": "accent/primary",
        "focus": "accent/primary",

        "kind/folder": "accent/primary",
        "kind/program": "status/success",
        "kind/file": "text/secondary",

        "editor/line": "bg/canvas",
        "editor/line-number": "text/disabled",
        "editor/line-number-current": "text/secondary",

        "window/border": "border/default",
        "window/close-hover": "closeRed",
        "window/close-glyph": "white",
        "window/app-mark": "accent/soft",
        "window/app-mark-glyph": "accent/primary",

        "taskbar/bg": "bg/surface@92",
        "taskbar/border": "border/default",
        "taskbar/tile-active": "accent/soft",
        "taskbar/tile-hover": "bg/subtle",
        "taskbar/running": "text/secondary",
        "start/bg": "accent/primary",
        "start/mark": "accent/on-primary",

        "wallpaper/top": "lilacLight",
        "wallpaper/middle": "lilac",
        "wallpaper/bottom": "periwinkle",
        "wallpaper/arc": "lilacArc@65",
        "wallpaper/fold": "lilacFold@72",

        // Charts (the Task Manager's graphs) and its heat map: a cell's
        // colour at a strength by how busy it is.
        "chart/line": "accent/primary",
        "chart/fill": "accent/primary@14",
        "chart/line-2": "status/info",
        "chart/fill-2": "status/info@10",
        "chart/grid": "border/default",
        "heat": "accent/primary",

        "cube/bg": "bg/surface",
        "cube/edge": "accent/primary",
        "cube/front": "text/primary",

        // Tiles (the puzzle): the board, an empty cell, a tile's face from
        // the lowest to the highest (those between are mixed, above it is
        // "top") and the two colours a number can take.
        "tiles/board": "bg/subtle",
        "tiles/cell": "bg/canvas",
        "tiles/low": "accent/soft",
        "tiles/high": "accent/primary",
        "tiles/top": "text/primary",
        "tiles/text-low": "text/primary",
        "tiles/text-high": "accent/on-primary"
    },

    // Spacing on a 4 px grid; corners step down window > card > control > row.
    "geometry": {
        "space/1": 4,
        "space/2": 8,
        "space/3": 12,
        "space/4": 16,
        "space/6": 24,
        "space/8": 32,
        "radius/row": 6,
        "radius/control": 8,
        "radius/tile": 10,
        "radius/card": 12,
        "radius/taskbar": 14,
        "radius/window": 16,
        "size/compact": 32,
        "size/control": 40,
        "size/touch": 48,
        "size/row": 32,
        "size/title-bar": 40,
        "size/toolbar": 48,
        "size/status": 28,
        "size/sidebar": 208,
        "size/scrollbar": 10,
        "size/check": 20,
        "size/icon": 16
    },

    // Fonts from /System/Assets/fonts, sizes in em pixels (as Figma's).
    "type": {
        "body": { "file": "Inter-Regular.ttf", "size": 13 },
        "body-strong": { "file": "Inter-Medium.ttf", "size": 13 },
        "title": { "file": "Inter-SemiBold.ttf", "size": 14 },
        "heading": { "file": "Inter-SemiBold.ttf", "size": 20 },
        "small": { "file": "Inter-Regular.ttf", "size": 12 },
        "small-strong": { "file": "Inter-Medium.ttf", "size": 12 },
        "label": { "file": "Inter-SemiBold.ttf", "size": 11 },
        "mono": { "file": "JetBrainsMono-Regular.ttf", "size": 13 }
    }
}
)aster"
