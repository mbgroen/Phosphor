.pragma library

// The kinds of computer Phosphor knows. Choosing one (or Phosphor detecting
// it) fills in the settings that suit it; everything stays editable under
// Advanced. "settings" are per protocol: top-level keys (port) plus the
// protocol's option group. Keys a preset sets are put back to their defaults
// when another system is chosen, unless the user changed them.

const defaults = {
    port: 0,
    vnc: { auth: "automatic" },
    rdp: {},
    ssh: {}
}

const list = [
    {
        k: "unknown", t: qsTr("Not specified"), badge: "",
        settings: {},
        tips: {}
    },
    {
        k: "macOS", t: "macOS", badge: "Mac",
        settings: {},
        tips: {
            vnc: qsTr("Turn on Screen Sharing in System Settings → General → Sharing. Sign in with your Mac user name and password."),
            ssh: qsTr("Turn on Remote Login in System Settings → General → Sharing."),
            rdp: qsTr("Macs don't have a Remote Desktop (RDP) server. Use VNC: it connects to Screen Sharing.")
        }
    },
    {
        k: "windows", t: "Windows", badge: "Win",
        settings: {},
        tips: {
            rdp: qsTr("Remote Desktop is built into Windows Pro, Enterprise and Server: Settings → System → Remote Desktop."),
            vnc: qsTr("Windows needs a VNC server such as RealVNC Server, TightVNC or UltraVNC. Remote Desktop (RDP) is usually the better choice."),
            ssh: qsTr("OpenSSH Server is an optional feature: Settings → System → Optional features.")
        }
    },
    {
        k: "linux", t: "Linux", badge: "Linux",
        settings: {},
        tips: {
            rdp: qsTr("GNOME (Ubuntu, Fedora) has Remote Desktop built in: Settings → System → Remote Desktop. Other desktops can use xrdp."),
            vnc: qsTr("Works with TigerVNC, x11vnc, wayvnc, RealVNC Server and others. Phosphor picks the sign-in method.")
        }
    },
    {
        k: "raspberryPi", t: "Raspberry Pi OS", badge: "Pi",
        settings: {},
        tips: {
            vnc: qsTr("Turn on VNC with sudo raspi-config → Interface Options, or in Raspberry Pi Imager. Sign in with your Pi's user name and password."),
            ssh: qsTr("Turn on SSH with sudo raspi-config → Interface Options, or in Raspberry Pi Imager."),
            rdp: qsTr("Raspberry Pi OS has no RDP server until you install xrdp. VNC works out of the box.")
        }
    },
    {
        k: "idrac", t: qsTr("Dell iDRAC"), badge: "iDRAC",
        settings: {
            vnc: { port: 5901, vnc: { auth: "vncpassword" } }
        },
        tips: {
            vnc: qsTr("In the iDRAC web interface: iDRAC Settings → Network → Services → VNC Server. Turn it on, set a VNC password (at most 8 characters) and leave SSL Encryption disabled. The iDRAC takes a few seconds to answer."),
            ssh: qsTr("SSH to the iDRAC opens its racadm command line."),
            rdp: qsTr("The iDRAC has no RDP. Use VNC for the server's screen.")
        }
    }
]

function find(k) {
    for (let i = 0; i < list.length; ++i)
        if (list[i].k === k) return list[i]
    return list[0]
}

function badge(k) { return find(k).badge }

function tip(k, proto) { return find(k).tips[proto] || "" }

function clone(o) { return JSON.parse(JSON.stringify(o)) }

// Returns a copy of conn with system k chosen and its settings applied.
function apply(conn, k) {
    const c = clone(conn)
    const proto = c.proto || "vnc"
    const old = find(c.os || "unknown").settings[proto] || {}
    const now = find(k).settings[proto] || {}
    // Put back what the previous system set, if the user didn't change it.
    for (const key in old) {
        if (typeof old[key] === "object") {
            const group = c[key] || {}
            for (const sub in old[key])
                if (group[sub] === old[key][sub]) group[sub] = (defaults[key] || {})[sub]
            c[key] = group
        } else if (c[key] === old[key]) {
            c[key] = defaults[key]
        }
    }
    for (const key in now) {
        if (typeof now[key] === "object") {
            const group = c[key] || {}
            for (const sub in now[key]) group[sub] = now[key][sub]
            c[key] = group
        } else {
            c[key] = now[key]
        }
    }
    c.os = k
    return c
}
