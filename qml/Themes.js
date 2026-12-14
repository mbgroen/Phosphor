.pragma library

// The themes Phosphor comes with. PTheme picks one (Prefs.theme) and the
// light or dark half of it (the Appearance setting), so every theme works in
// System, Light and Dark.
//
// Each theme only lists what differs from "phosphor", the default; the rest
// comes from there. Keys are PTheme's property names.
//   shape.fonts / shape.mono: font families to try, first one installed wins.
//     "$app" is the font Phosphor brings (Inter / JetBrains Mono), "$system"
//     the operating system's own interface font.
//   shape.selection: how the selected sidebar row is marked: "bar" (the
//     accent bar at its edge) or "fill" (only the tint).
//   shape.scanlines: faint lines over screen previews, like a CRT.
//   proto: protocol tints on light surfaces; glass: on the always-dark
//     screen previews, and in dark mode.

var order = ["phosphor", "amber", "macos", "windows11", "ubuntu"]

// Neutral (untinted) always-dark chrome for the system-styled themes.
var neutralChrome = {
    chromeBg: "#0A0A0B", chromeBar: "#0F0F10", chromePanel: "#141415", chromeSunken: "#0C0C0D",
    chromeRaised: "#1C1C1E", chromeHover: "#2A2A2C", chromeLine: "#2A2A2C", chromeDivider: "#38383A",
    chromeText: "#F2F2F2", chromeTextSecondary: "#B0B0B3", chromeTextTertiary: "#8E8E92"
}

var themes = {
    phosphor: {
        name: "Phosphor",
        shape: { fonts: ["$app"], mono: ["$app"], radius: 8, radiusLarge: 12, selection: "bar", scanlines: true },
        light: {
            accent: "#0B7F60", accentHover: "#096B51", accentText: "#0A7559", accentSoft: "#DDF3EA", onAccent: "#FFFFFF",
            window: "#F4F7F6", sidebar: "#E8EEEC", sidebarSelected: "#D5E1DD", surface: "#EEF2F1", surfaceRaised: "#FFFFFF",
            card: "#FFFFFF", screen: "#1A2124", rowAlt: "#F0F4F3", rowHover: "#E6EDEB", border: "#DAE2DF", borderStrong: "#82948E",
            text: "#162020", textSecondary: "#5C6B67", textTertiary: "#66746F",
            success: "#1F8A52", successSoft: "#E2F3E8", warning: "#9E5A0C", warningSoft: "#FAEEDD", danger: "#C2352B", dangerSoft: "#FBE6E4",
            toast: "#1F2628", online: "#1F8A52", offline: "#8A9692", star: "#F5C84B"
        },
        dark: {
            accent: "#2BD3A2", accentHover: "#4FE3B7", accentText: "#2BD3A2", accentSoft: "#123A30", onAccent: "#04231A",
            window: "#121618", sidebar: "#0D1012", sidebarSelected: "#1E2629", surface: "#171C1E", surfaceRaised: "#1B2124",
            card: "#192023", screen: "#0A0D0E", rowAlt: "#161B1D", rowHover: "#20282B", border: "#263033", borderStrong: "#5E6E72",
            text: "#E6ECEA", textSecondary: "#93A19D", textTertiary: "#7D8A86",
            success: "#3FCF73", successSoft: "#16351F", warning: "#F0A14A", warningSoft: "#3A2A16", danger: "#FF6B61", dangerSoft: "#3A1C1A",
            toast: "#2A3336", online: "#3FCF73", offline: "#8A9692", star: "#F5C84B"
        },
        chrome: {
            glow: "#2BD3A2",
            chromeBg: "#08090A", chromeBar: "#0B0E0F", chromePanel: "#0E1213", chromeSunken: "#0A0D0E",
            chromeRaised: "#151B1D", chromeHover: "#1C2427", chromeLine: "#1F2729", chromeDivider: "#2A3436",
            chromeText: "#E6ECEA", chromeTextSecondary: "#A7B4B0", chromeTextTertiary: "#7F8D89",
            chromeDanger: "#FF8A80", chromeRecord: "#FF5A4E"
        },
        proto: { vnc: "#0B7F60", rdp: "#2C74C9", ssh: "#8A6508", spice: "#7547C6", serial: "#C2512A" },
        glass: { vnc: "#2BD3A2", rdp: "#6FB6FF", ssh: "#E6C35C", spice: "#C29BFF", serial: "#FF9F7A" }
    },

    // Amber monochrome terminals: warm neutrals with an amber glow, just as
    // Phosphor pairs graphite with green. Monospaced type throughout.
    amber: {
        name: "Phosphor Amber",
        short: "Amber",
        shape: { fonts: ["JetBrains Mono", "$app"], mono: ["$app"], radius: 4, radiusLarge: 6, selection: "bar", scanlines: true },
        light: {
            accent: "#A65A00", accentHover: "#8C4B00", accentText: "#8C4B00", accentSoft: "#F3E0BA", onAccent: "#FFFFFF",
            window: "#F6F0E2", sidebar: "#EDE3CB", sidebarSelected: "#E2D2AC", surface: "#F0E8D6", surfaceRaised: "#FFFBF1",
            card: "#FFFBF1", screen: "#1A1206", rowAlt: "#F2EADA", rowHover: "#E9DEC6", border: "#DCCBA6", borderStrong: "#9C7E4A",
            text: "#2B1D08", textSecondary: "#6B5330", textTertiary: "#735A33",
            toast: "#2E2820", online: "#5E7A00", offline: "#9A8C74", star: "#E0A100"
        },
        dark: {
            accent: "#FFB000", accentHover: "#FFC233", accentText: "#FFB000", accentSoft: "#3A2C10", onAccent: "#231700",
            window: "#17140F", sidebar: "#110F0B", sidebarSelected: "#2A241A", surface: "#1B1813", surfaceRaised: "#211D17",
            card: "#1D1914", screen: "#0B0906", rowAlt: "#1A1712", rowHover: "#2A251D", border: "#2E281F", borderStrong: "#6E6252",
            text: "#EDE6DA", textSecondary: "#A89C8A", textTertiary: "#948875",
            toast: "#2E2820", offline: "#8E836F", star: "#FFB000"
        },
        chrome: {
            glow: "#FFB000",
            chromeBg: "#0A0806", chromeBar: "#0E0B08", chromePanel: "#121009", chromeSunken: "#0B0906",
            chromeRaised: "#1A1610", chromeHover: "#241E16", chromeLine: "#2A2419", chromeDivider: "#362E22",
            chromeText: "#EDE6DA", chromeTextSecondary: "#B4A894", chromeTextTertiary: "#8E836F"
        },
        proto: { vnc: "#A65A00", rdp: "#8C4B00", ssh: "#A65A00", spice: "#7A4300", serial: "#B5520A" },
        glass: { vnc: "#FFB000", rdp: "#FFC94D", ssh: "#FFB000", spice: "#FFC94D", serial: "#FF9500" }
    },

    // At home beside Finder and System Settings.
    macos: {
        name: "macOS",
        shape: { fonts: ["$system", "SF Pro Text", "$app"], mono: ["SF Mono", "Menlo", "$app"], radius: 7, radiusLarge: 12, selection: "fill", scanlines: false },
        light: {
            accent: "#007AFF", accentHover: "#0066D6", accentText: "#0062CC", accentSoft: "#E3EEFF", onAccent: "#FFFFFF",
            window: "#FFFFFF", sidebar: "#ECECF0", sidebarSelected: "#DCDCE1", surface: "#F5F5F7", surfaceRaised: "#FFFFFF",
            card: "#FFFFFF", screen: "#1C1C1E", rowAlt: "#F5F5F7", rowHover: "#EDEDF0", border: "#E3E3E8", borderStrong: "#8E8E93",
            text: "#1D1D1F", textSecondary: "#6E6E73", textTertiary: "#6E6E73",
            success: "#248A3D", successSoft: "#E3F4E7", warning: "#A05A00", warningSoft: "#FBEEDC", danger: "#D70015", dangerSoft: "#FDE6E8",
            toast: "#2C2C2E", online: "#248A3D", offline: "#8E8E93", star: "#FFCC00"
        },
        dark: {
            accent: "#0A84FF", accentHover: "#409CFF", accentText: "#409CFF", accentSoft: "#1B3556", onAccent: "#FFFFFF",
            window: "#1E1E1E", sidebar: "#2A2A2D", sidebarSelected: "#48484C", surface: "#252527", surfaceRaised: "#2C2C2E",
            card: "#2A2A2C", screen: "#0E0E0F", rowAlt: "#232325", rowHover: "#333336", border: "#3A3A3C", borderStrong: "#8E8E93",
            text: "#F5F5F7", textSecondary: "#A1A1A6", textTertiary: "#98989D",
            success: "#30D158", successSoft: "#173823", warning: "#FF9F0A", warningSoft: "#3D2A10", danger: "#FF453A", dangerSoft: "#3F1C1A",
            toast: "#3A3A3C", online: "#30D158", offline: "#8E8E93", star: "#FFD60A"
        },
        chrome: Object.assign({ glow: "#409CFF" }, neutralChrome),
        proto: { vnc: "#248A3D", rdp: "#007AFF", ssh: "#A05A00", spice: "#8944AB", serial: "#C93400" },
        glass: { vnc: "#30D158", rdp: "#409CFF", ssh: "#FFD60A", spice: "#DA8FFF", serial: "#FF9F0A" }
    },

    // Fluent: a grey sidebar beside a lighter content layer, small corners.
    windows11: {
        name: "Windows 11",
        shape: { fonts: ["Segoe UI Variable Text", "Segoe UI Variable", "Segoe UI", "$app"], mono: ["Cascadia Mono", "Consolas", "$app"], radius: 4, radiusLarge: 8, selection: "bar", scanlines: false },
        light: {
            accent: "#005FB8", accentHover: "#1975C5", accentText: "#005FB8", accentSoft: "#E0ECF8", onAccent: "#FFFFFF",
            window: "#F9F9F9", sidebar: "#F0F0F0", sidebarSelected: "#E3E3E3", surface: "#F3F3F3", surfaceRaised: "#FFFFFF",
            card: "#FFFFFF", screen: "#202020", rowAlt: "#F5F5F5", rowHover: "#EDEDED", border: "#E5E5E5", borderStrong: "#8A8A8A",
            text: "#1A1A1A", textSecondary: "#5D5D5D", textTertiary: "#616161",
            success: "#0F7B0F", successSoft: "#DFF6DD", warning: "#9D5D00", warningSoft: "#FFF4CE", danger: "#C42B1C", dangerSoft: "#FDE7E9",
            toast: "#2B2B2B", online: "#0F7B0F", offline: "#8A8A8A", star: "#F7C400"
        },
        dark: {
            accent: "#60CDFF", accentHover: "#7AD6FF", accentText: "#60CDFF", accentSoft: "#1F3A4D", onAccent: "#000000",
            window: "#272727", sidebar: "#202020", sidebarSelected: "#2D2D2D", surface: "#2B2B2B", surfaceRaised: "#2D2D2D",
            card: "#2B2B2B", screen: "#121212", rowAlt: "#252525", rowHover: "#323232", border: "#383838", borderStrong: "#9A9A9A",
            text: "#FFFFFF", textSecondary: "#C5C5C5", textTertiary: "#A8A8A8",
            success: "#6CCB5F", successSoft: "#1E3A1C", warning: "#FFB900", warningSoft: "#3D3214", danger: "#FF99A4", dangerSoft: "#442726",
            toast: "#3A3A3A", online: "#6CCB5F", offline: "#9A9A9A", star: "#FFD43B"
        },
        chrome: Object.assign({ glow: "#60CDFF" }, neutralChrome),
        proto: { vnc: "#0F7B0F", rdp: "#005FB8", ssh: "#8A6A00", spice: "#8764B8", serial: "#C43E1C" },
        glass: { vnc: "#6CCB5F", rdp: "#60CDFF", ssh: "#FCE100", spice: "#D7A8FF", serial: "#FF8C64" }
    },

    // Yaru, Ubuntu's own look: Ubuntu orange and the Ubuntu fonts.
    ubuntu: {
        name: "Ubuntu",
        shape: { fonts: ["Ubuntu", "$app"], mono: ["Ubuntu Mono", "$app"], radius: 6, radiusLarge: 12, selection: "fill", scanlines: false },
        light: {
            // A deeper orange than Ubuntu's E95420, so white text on it reads well.
            accent: "#C7461A", accentHover: "#B03C14", accentText: "#B83C12", accentSoft: "#FBE3D9", onAccent: "#FFFFFF",
            window: "#FAFAFA", sidebar: "#EBEBED", sidebarSelected: "#DADADC", surface: "#F2F2F2", surfaceRaised: "#FFFFFF",
            card: "#FFFFFF", screen: "#2C2C2C", rowAlt: "#F4F4F4", rowHover: "#E8E8E8", border: "#DCDCDC", borderStrong: "#8A8A8A",
            text: "#3D3D3D", textSecondary: "#666666", textTertiary: "#6E6E6E",
            success: "#26822F", successSoft: "#E1F2E3", warning: "#9A5B00", warningSoft: "#FBEEDC", danger: "#C01C28", dangerSoft: "#FBE4E5",
            toast: "#303030", online: "#26822F", offline: "#8A8A8A", star: "#F99B11"
        },
        dark: {
            accent: "#E95420", accentHover: "#F06A3A", accentText: "#F47D4E", accentSoft: "#4A2A1E", onAccent: "#FFFFFF",
            window: "#242424", sidebar: "#303030", sidebarSelected: "#454545", surface: "#2A2A2A", surfaceRaised: "#363636",
            card: "#363636", screen: "#141414", rowAlt: "#2A2A2A", rowHover: "#3A3A3A", border: "#3A3A3A", borderStrong: "#8C8C8C",
            text: "#FFFFFF", textSecondary: "#BDBDBD", textTertiary: "#ABABAB",
            success: "#5FCF6B", successSoft: "#1C3A20", warning: "#F99B11", warningSoft: "#3D2C12", danger: "#FF7B63", dangerSoft: "#45211C",
            toast: "#3A3A3A", online: "#5FCF6B", offline: "#8C8C8C", star: "#F99B11"
        },
        chrome: Object.assign({ glow: "#F47D4E" }, neutralChrome),
        proto: { vnc: "#26822F", rdp: "#0068D0", ssh: "#A15C00", spice: "#7764D8", serial: "#C7461A" },
        glass: { vnc: "#5FCF6B", rdp: "#4FA3F7", ssh: "#F9B84B", spice: "#A897F0", serial: "#FF7F50" }
    }
}

function has(id) { return themes.hasOwnProperty(id) }

// Everything PTheme needs for one theme in one mode, the gaps filled from
// Phosphor.
function resolve(id, dark) {
    var base = themes.phosphor
    var t = has(id) ? themes[id] : base
    var mode = dark ? "dark" : "light"
    var out = {}
    Object.assign(out, base[mode], t[mode], base.chrome, t.chrome || {})
    out.shape = Object.assign({}, base.shape, t.shape || {})
    out.proto = Object.assign({}, base.proto, t.proto || {})
    out.glass = Object.assign({}, base.glass, t.glass || {})
    return out
}

// A few colours of each theme for the small previews in Settings.
function swatches(dark) {
    return order.map(function (id) {
        var r = resolve(id, dark)
        return { id: id, name: themes[id].name, short: themes[id].short || themes[id].name, window: r.window, sidebar: r.sidebar, accent: r.accent,
                 screen: r.screen, line: r.border, glow: r.glow }
    })
}
