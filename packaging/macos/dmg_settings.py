# Layout of Phosphor's disk image, for dmgbuild (https://github.com/dmgbuild/dmgbuild).
# scripts/package-macos.sh runs:
#   dmgbuild -s packaging/macos/dmg_settings.py -D app=<Phosphor.app> \
#            -D resources=packaging/macos "Phosphor" <out.dmg>
#
# The Finder window shows the app on the left and a link to Applications on
# the right, over a background with an arrow between them. dmgbuild writes
# the window layout itself, so no Finder scripting is needed (it works the
# same on a build server). Icon positions match tools/render_dmg_background.cpp.
import os.path

app = defines["app"]  # noqa: F821 (dmgbuild provides `defines`)
here = defines.get("resources", "packaging/macos")  # noqa: F821
app_name = os.path.basename(app)

format = "UDZO"
filesystem = "HFS+"
files = [app]
symlinks = {"Applications": "/Applications"}
icon = os.path.join(here, "Phosphor.icns")  # the mounted volume's icon

# 1x and Retina pictures in one TIFF (tiffutil -cathidpicheck)
background = os.path.join(here, "dmg-background.tiff")
window_rect = ((200, 140), (660, 400))
default_view = "icon-view"
show_status_bar = False
show_tab_view = False
show_toolbar = False
show_pathbar = False
show_sidebar = False
show_icon_preview = False
arrange_by = None
icon_size = 112
text_size = 13
label_pos = "bottom"
icon_locations = {
    app_name: (170, 215),
    "Applications": (490, 215),
}
