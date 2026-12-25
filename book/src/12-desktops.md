# Desktops, window managers and display managers {#desktops}

## Parts of a desktop

| Part | Role | Examples |
|---|---|---|
| Display manager | Login, starts the session | GDM, SDDM, LightDM, greetd, Ly |
| Session manager | Starts and stops components | `gnome-session`, `startplasma-wayland`, systemd user units |
| Compositor or window manager | Windows, outputs, input | Mutter, KWin, Xfwm4, Openbox |
| Shell | Panel, launcher, notifications | GNOME Shell, `plasmashell`, `xfce4-panel` |
| Settings daemon | Theme, keys, monitor layout | `gnome-settings-daemon`, `xfsettingsd`, `kscreen` |
| Portal backend | File chooser, screen capture | `xdg-desktop-portal-*` |

## Desktops in December 2026

| Desktop | Toolkit | Window manager or compositor | X11 session | Wayland session |
|---|---|---|---|---|
| GNOME 51 | GTK 4, libadwaita | Mutter | Removed in 50 | Only one |
| KDE Plasma 6.8 | Qt 6, KDE Frameworks | KWin | Removed in 6.8 | Only one |
| Xfce 4.20 | GTK 3 | Xfwm4 | Default | Preview; `xfwl4` in 4.22pre1 |
| LXQt 2.5 | Qt 6 | Any: Openbox, labwc, KWin... | Yes | Yes, with a compositor of your choice |
| LXDE | GTK 2 (3 in part) | Openbox | Yes | No |
| MATE | GTK 3 | Marco | Default | In progress, with Wayfire or labwc |
| Cinnamon 6.8 | GTK 3, Clutter | Muffin | Default | Yes, no longer experimental |
| COSMIC | iced (Rust) | cosmic-comp (Smithay) | No | Only one |
| Budgie | GTK, moving to Qt | labwc and others | Version dependent | Yes |
| Enlightenment | EFL | Enlightenment | Default | Yes, partial |
| Pantheon | GTK 4 | Gala (libmutter) | Yes | Yes |
| Deepin | Qt | KWin fork, Treeland | Yes | In progress |
| Trinity | TQt 3 | TWin | Yes | No |

The rows for Budgie, Enlightenment, Pantheon and Deepin were not checked against a December
2026 release; check your distribution.

### LXDE and LXQt

LXDE (2006) is a set of independent light programs: LXPanel, PCManFM, LXSession, with Openbox.
Its main developer started a Qt version, which merged with Razor-qt in 2013 to become **LXQt**.
LXDE receives only maintenance. Raspberry Pi OS used it for years, and now uses labwc with its
own panel.

### Xfce

Xfce is modular: `xfwm4`, `xfce4-panel`, `xfdesktop`, Thunar, `xfconf` for the settings. Version
4.20 made most components work on Wayland with an external compositor. Pre-release 4.22pre1
(2026-12-16) contains `xfwl4`, a compositor written in Rust with Smithay. The X11 session stays.

### GNOME and KDE Plasma

GNOME puts the shell and the compositor in one process, with extensions in JavaScript. Plasma
separates `kwin_wayland` and `plasmashell`: a crash of the panel does not close the windows, and
Qt applications can reconnect to a restarted KWin.

## Window managers and compositors without a desktop

| Style | X11 | Wayland |
|---|---|---|
| Tiling | i3, bspwm, awesome, dwm, xmonad, qtile | Sway, Hyprland, river, dwl, niri, qtile |
| Stacking | Openbox, Fluxbox, IceWM, FVWM, twm | labwc, Wayfire |
| Compositing manager only | picom, xcompmgr | Not applicable |

## Display managers

The display manager runs on its own VT, authenticates with PAM, and starts the command from a
session file: `/usr/share/wayland-sessions/*.desktop` or `/usr/share/xsessions/*.desktop`.

```sh
systemctl status display-manager
loginctl list-sessions; loginctl show-session "$XDG_SESSION_ID" -p Type -p Desktop -p Seat -p VTNr
ls /usr/share/{wayland-sessions,xsessions}/
echo "$XDG_CURRENT_DESKTOP $XDG_SESSION_TYPE"
loginctl seat-status                      # devices of the seat: GPU, inputs, cameras
```

## Configure outputs from the command line

| Environment | Command |
|---|---|
| X11 | `xrandr --output DP-1 --mode 2560x1440 --rate 144` |
| GNOME | `gdctl show`, `gdctl set`; file `~/.config/monitors.xml` |
| KDE Plasma | `kscreen-doctor -o`, `kscreen-doctor output.DP-1.mode.2560x1440@144` |
| Sway, labwc, other wlroots | `wlr-randr --output DP-1 --mode 2560x1440@144Hz`, `kanshi` |
| Sway | `swaymsg -t get_outputs` |
| Hyprland | `hyprctl monitors all` |
| COSMIC | `cosmic-randr list` |
| Console, all | Kernel parameter `video=DP-1:2560x1440@144` |
