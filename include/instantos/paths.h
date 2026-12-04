/* Where the system keeps things (plans/layout.md), for C and C++ programs:
 *
 *   /Apps/<Name>/        app bundles (app.json, NAME.app, its icon; <ui/app.hpp>)
 *   /System/Assets/      icons, cursors, backgrounds, images, fonts
 *   /System/Drivers/     the .idrv driver modules
 *   /System/Themes/      theme files (<ui/theme.hpp>)
 *   /Users/              the users' homes
 *   /XTDrives/<label>    the other partitions, read-only
 *
 * The Unix directories (/bin, /lib, /etc, ...) stay where POSIX software
 * expects them. The old names (/bin/icons, /bin/NAME.ttf, /lib/drivers, /mnt,
 * /bin/<app>, /opt/ladybird) still work for now: kernel aliases. */
#ifndef INSTANTOS_PATHS_H
#define INSTANTOS_PATHS_H

#define INSTANTOS_APPS_DIR "/Apps"
#define INSTANTOS_SYSTEM_DIR "/System"
#define INSTANTOS_ASSETS_DIR "/System/Assets"
#define INSTANTOS_ICONS_DIR "/System/Assets/icons/"
#define INSTANTOS_FONTS_DIR "/System/Assets/fonts/"
#define INSTANTOS_CURSORS_DIR "/System/Assets/cursors/"
#define INSTANTOS_IMAGES_DIR "/System/Assets/images/"
#define INSTANTOS_BACKGROUNDS_DIR "/System/Assets/backgrounds"
#define INSTANTOS_DRIVERS_DIR "/System/Drivers"
#define INSTANTOS_THEMES_DIR "/System/Themes/"
#define INSTANTOS_USERS_DIR "/Users"
#define INSTANTOS_XTDRIVES_DIR "/XTDrives"

#endif
