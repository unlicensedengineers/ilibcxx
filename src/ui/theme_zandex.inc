R"zandex(
// Zandex, the default look (Figma "Zandex": collections "Zandex · Light",
// "Zandex · Dark" and "Zandex · Size", text styles "Zandex/*").
//
// Every colour the desktop and the base programs draw is a variable here.
// A value is "#rrggbb", "#rrggbbaa", the name of a palette colour or of
// another token, optionally with "@NN" after it: that colour at NN% opacity
// ("ink@8"). Tokens may name tokens; "tokens" holds the ones both modes
// share, "modes" what differs. Most mode values are written as hex, next to
// the Figma variable they come from, to keep the file small. To change a
// colour for yourself, put it in ~/.config/theme.json instead:
//
//   { "mode": "dark", "accent": "teal", "tokens": { "kind/folder": "#b0621c" } }
//
// Its source is the UI library's src/ui/theme_zandex.inc, compiled in as the
// fallback; CMake writes it to /System/Themes/Zandex.json.
{
    "name": "Zandex",

    "palette": {
        "white": "#ffffff",
        "black": "#000000",
        "ink": "#0b0f17",
        "action": "#2559e0",
        "actionHover": "#2250cc",
        "actionPress": "#1c44ad",
        "onAction": "#f7f9ff",
        "closeRed": "#d63c32"
    },

    "modes": {
        "light": {
            "bg/canvas": "#f3f5f9",            // surface/sidebar
            "bg/surface": "#ffffff",           // surface/window
            "bg/subtle": "#eceff4",            // surface/raised
            "bg/chrome": "#f5f7fa",            // surface/chrome: title bars, toolbars, the taskbar
            "bg/selected": "#e3eafc",          // surface/selected
            "border/default": "#d4d9e2",       // line/strong
            "border/quiet": "#e6e9ef",         // line/quiet
            "border/control": "#8a93a3",       // line/boundary
            "overlay/bg": "#ffffff",           // surfaces on the wallpaper: the sign-in pill, cards
            "overlay/border": "#dde1e8",
            "text/primary": "ink",             // ink/primary
            "text/strong": "#3c4454",          // ink/secondary
            "text/secondary": "#5b6474",       // ink/tertiary
            "text/disabled": "#a7aebb",        // ink/disabled
            "accent/primary": "action",        // action/default
            "accent/hover": "actionHover",
            "accent/pressed": "actionPress",
            "accent/soft": "#e3eafc",          // action/tint
            "accent/soft-text": "#1c44ad",     // action/tint-ink
            "accent/on-primary": "onAction",
            "focus": "ink",                    // focus/ring
            "status/success": "#12805a",
            "status/success-bg": "#e3f5ec",
            "status/warning": "#8f6200",
            "status/warning-bg": "#fbf3dc",
            "status/danger": "#b4481a",
            "status/danger-bg": "#fdeee6",
            "status/info": "#1c44ad",
            "status/info-bg": "#e3eafc",

            "app/violet": "#6a55c9",
            "app/blue": "#2f6fc0",
            "app/teal": "#13848a",
            "app/green": "#2f8a52",
            "app/yellow": "#8a7612",
            "app/orange": "#b0621c",
            "app/coral": "#c0473d",

            "shadow": "ink",
            "tooltip/bg": "ink",
            "tooltip/text": "white",
            "scrim": "ink@32",
            "scrollbar/thumb": "border/control@45",
            "scrollbar/thumb-hover": "border/control@75",
            "editor/find": "status/warning-bg",

            "wallpaper/base": "#dde3ec",       // surface/wallpaper
            "wallpaper/mark": "#d0d8e4",       // surface/wallpaper-mark
            "wallpaper/accent": "#c3cfe2",     // surface/wallpaper-accent

            "terminal/bg": "bg/canvas",        // the terminal body (Zandex design)
            "terminal/fg": "text/primary",
            "terminal/0": "#383a42", "terminal/1": "#c0473d", "terminal/2": "#2f8a52", "terminal/3": "#8a7612",
            "terminal/4": "#2f6fc0", "terminal/5": "#6a55c9", "terminal/6": "#13848a", "terminal/7": "#a7aebb",
            "terminal/8": "#5b6474", "terminal/9": "#d0594f", "terminal/10": "#3a9a60", "terminal/11": "#a08a1a",
            "terminal/12": "#2559e0", "terminal/13": "#7d69d6", "terminal/14": "#1a959b", "terminal/15": "#0b0f17"
        },
        "dark": {
            "bg/canvas": "#070a11",
            "bg/surface": "#0b0f17",
            "bg/subtle": "#141a25",
            "bg/chrome": "#080b13",
            "bg/selected": "#13213f",
            "border/default": "#262d3c",
            "border/quiet": "#1b2130",
            "border/control": "#6a7488",
            "overlay/bg": "#1c2230",
            "overlay/border": "#2c3344",
            "text/primary": "#ecf0f7",
            "text/strong": "#b7bfcd",
            "text/secondary": "#9ea7b7",
            "text/disabled": "#545c6b",
            "accent/primary": "action",
            "accent/hover": "actionHover",
            "accent/pressed": "actionPress",
            "accent/soft": "#11284d",
            "accent/soft-text": "#9cbdff",
            "accent/on-primary": "onAction",
            "focus": "#e6ecff",
            "status/success": "#3fd08f",
            "status/success-bg": "#0a1d16",
            "status/warning": "#ffc24a",
            "status/warning-bg": "#211a08",
            "status/danger": "#ff7d3b",
            "status/danger-bg": "#2b1208",
            "status/info": "#9cbdff",
            "status/info-bg": "#11284d",

            "app/violet": "#a794ea",
            "app/blue": "#6aa6f0",
            "app/teal": "#46bcc2",
            "app/green": "#6dbe8a",
            "app/yellow": "#c4b04f",
            "app/orange": "#de9a55",
            "app/coral": "#e9837b",

            "shadow": "black",
            "tooltip/bg": "#1c2230",
            "tooltip/text": "text/primary",
            "scrim": "black@55",
            "scrollbar/thumb": "border/control@50",
            "scrollbar/thumb-hover": "border/control@80",
            "editor/find": "status/warning@30",

            "wallpaper/base": "#03050a",
            "wallpaper/mark": "#0a0f1a",
            "wallpaper/accent": "#101a30",

            "terminal/bg": "bg/canvas",        // the terminal body (Zandex design)
            "terminal/fg": "text/primary",
            "terminal/0": "#141a25", "terminal/1": "#e9837b", "terminal/2": "#6dbe8a", "terminal/3": "#c4b04f",
            "terminal/4": "#6aa6f0", "terminal/5": "#a794ea", "terminal/6": "#46bcc2", "terminal/7": "#b7bfcd",
            "terminal/8": "#545c6b", "terminal/9": "#f2a29b", "terminal/10": "#8fd6a8", "terminal/11": "#ffc24a",
            "terminal/12": "#9cbdff", "terminal/13": "#c4b6f5", "terminal/14": "#7fd4d9", "terminal/15": "#ffffff"
        }
    },

    // The accent colours Settings › Colors offers ("accent": "teal" in
    // ~/.config/theme.json). The first is the default. Each keeps 4.5:1 with
    // the light text on it, in both modes.
    "accents": {
        "blue": {
            "name": "Blue",
            "light": { "accent/primary": "action", "accent/hover": "actionHover", "accent/pressed": "actionPress", "accent/soft": "#e3eafc" },
            "dark": { "accent/primary": "action", "accent/hover": "actionHover", "accent/pressed": "actionPress", "accent/soft": "#11284d" }
        },
        "violet": {
            "name": "Violet",
            "light": { "accent/primary": "#6a55c9", "accent/hover": "#5c48b5", "accent/pressed": "#4e3c9e", "accent/soft": "#eeedfd" },
            "dark": { "accent/primary": "#6a55c9", "accent/hover": "#5c48b5", "accent/pressed": "#4e3c9e", "accent/soft": "#1d1940" }
        },
        "teal": {
            "name": "Teal",
            "light": { "accent/primary": "#0f767c", "accent/hover": "#0c6469", "accent/pressed": "#0a5357", "accent/soft": "#ddf3f3" },
            "dark": { "accent/primary": "#0f767c", "accent/hover": "#0c6469", "accent/pressed": "#0a5357", "accent/soft": "#0d2d2f" }
        },
        "green": {
            "name": "Green",
            "light": { "accent/primary": "#237a47", "accent/hover": "#1d683c", "accent/pressed": "#175631", "accent/soft": "#e3f5ec" },
            "dark": { "accent/primary": "#237a47", "accent/hover": "#1d683c", "accent/pressed": "#175631", "accent/soft": "#0a1d16" }
        },
        "orange": {
            "name": "Orange",
            "light": { "accent/primary": "#a5561a", "accent/hover": "#8f4a16", "accent/pressed": "#7a3f13", "accent/soft": "#fdeee6" },
            "dark": { "accent/primary": "#a5561a", "accent/hover": "#8f4a16", "accent/pressed": "#7a3f13", "accent/soft": "#2b1208" }
        },
        "coral": {
            "name": "Coral",
            "light": { "accent/primary": "#b53d33", "accent/hover": "#9e352c", "accent/pressed": "#882d26", "accent/soft": "#fde8e6" },
            "dark": { "accent/primary": "#b53d33", "accent/hover": "#9e352c", "accent/pressed": "#882d26", "accent/soft": "#2e100e" }
        },
        "graphite": {
            "name": "Graphite",
            "light": { "accent/primary": "#3c4454", "accent/hover": "#323947", "accent/pressed": "#282e3a", "accent/soft": "#eceff4" },
            "dark": { "accent/primary": "#5b6474", "accent/hover": "#4f5766", "accent/pressed": "#434a58", "accent/soft": "#1c2230" }
        }
    },

    // What the controls and the desktop use, in terms of the tokens above.
    "tokens": {
        "window": "bg/surface",
        "panel": "bg/canvas",
        "field": "bg/surface",
        "divider": "border/quiet",
        "text/unfocused": "text/secondary",

        "control/hover": "bg/subtle",
        "control/pressed": "border/default",
        "selection": "bg/selected",
        "selection/text": "text/primary",
        "selection/marker": "accent/primary",
        "terminal/selection": "bg/selected",
        "terminal/cursor": "accent/primary",

        "kind/folder": "app/blue",
        "kind/program": "app/green",
        "kind/file": "text/secondary",

        "editor/line": "bg/canvas",
        "editor/line-number": "text/disabled",
        "editor/line-number-current": "text/secondary",

        "syntax/keyword": "app/violet",
        "syntax/type": "app/teal",
        "syntax/string": "app/green",
        "syntax/number": "app/orange",
        "syntax/comment": "text/secondary",
        "syntax/preproc": "app/blue",
        "syntax/function": "text/primary",

        "window/border": "border/default",
        "window/title-bar": "bg/chrome",
        "window/title-line": "border/quiet",
        "window/close-hover": "closeRed",
        "window/close-glyph": "white",
        "window/app-mark": "bg/chrome",
        "window/app-mark-glyph": "app/blue",

        "taskbar/bg": "bg/chrome",
        "taskbar/border": "border/default",
        "taskbar/tile-active": "bg/subtle",
        "taskbar/tile-hover": "border/quiet",
        "taskbar/running": "text/secondary",
        "taskbar/search": "bg/subtle",
        "start/bg": "accent/soft",
        "start/mark": "text/primary",

        "wallpaper/top": "wallpaper/base",
        "wallpaper/middle": "wallpaper/base",
        "wallpaper/bottom": "wallpaper/base",
        "wallpaper/arc": "wallpaper/accent",
        "wallpaper/fold": "wallpaper/mark",

        "chart/line": "accent/primary",
        "chart/fill": "accent/primary@14",
        "chart/line-2": "app/teal",
        "chart/fill-2": "app/teal@10",
        "chart/grid": "border/quiet",
        "heat": "accent/primary",

        "cube/bg": "bg/surface",
        "cube/edge": "accent/primary",
        "cube/front": "text/primary",

        "tiles/board": "bg/subtle",
        "tiles/cell": "bg/canvas",
        "tiles/low": "accent/soft",
        "tiles/high": "accent/primary",
        "tiles/top": "text/primary",
        "tiles/text-low": "text/primary",
        "tiles/text-high": "accent/on-primary"
    },

    // "Zandex · Size": a 4 px grid; windows, tiles and cards 12, controls
    // and rows 8.
    "geometry": {
        "space/1": 4,
        "space/2": 8,
        "space/3": 12,
        "space/4": 16,
        "space/6": 24,
        "space/8": 32,
        "radius/row": 8,
        "radius/control": 8,
        "radius/tile": 12,
        "radius/card": 12,
        "radius/taskbar": 0,
        "radius/window": 12,
        "size/compact": 32,
        "size/control": 36,
        "size/touch": 44,
        "size/row": 36,
        "size/title-bar": 40,
        "size/toolbar": 52,
        "size/status": 32,
        "size/sidebar": 212,
        "size/scrollbar": 10,
        "size/check": 18,
        "size/icon": 16
    },

    // Fonts from /System/Assets/fonts, sizes in em pixels (as Figma's).
    "type": {
        "body": { "file": "Inter-Regular.ttf", "size": 13 },
        "body-strong": { "file": "Inter-Medium.ttf", "size": 13 },
        "title": { "file": "Inter-SemiBold.ttf", "size": 14 },
        "heading": { "file": "Inter-SemiBold.ttf", "size": 18 },
        "small": { "file": "Inter-Regular.ttf", "size": 12 },
        "small-strong": { "file": "Inter-Medium.ttf", "size": 12 },
        "label": { "file": "Inter-SemiBold.ttf", "size": 12 },
        "mono": { "file": "JetBrainsMono-Regular.ttf", "size": 13 }
    }
}
)zandex"
