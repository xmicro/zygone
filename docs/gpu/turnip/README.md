# Adreno: Turnip

lfdevs' Mesa on an Adreno: Turnip for Vulkan, and a kgsl OpenGL driver the desktop draws with. Seen on an
Adreno 610.

## Install the Mesa

1. **Give the container the GPU.** In its configuration in the Droidspaces app, turn on
   [GPU access](https://github.com/ravindu644/Droidspaces-OSS/blob/main/Documentation/Features.md#gpu-access)
   and restart it. `ls /dev/kgsl-3d0` in the container then finds the GPU.
2. **Install the Mesa.** In the container, as root, follow
   [mesa-for-android-container](https://github.com/lfdevs/mesa-for-android-container#installation) with its latest
   release for your distribution. The release that ran here is in
   [Devices](../../DEVICES.md#the-guests-mesa-settings-measured).
3. **[Set](../../GPU.md#pick-what-draws)** `DESKTOP_GPU=turnip` in the app, and restart the container.

[A desktop that is not root](../../DESKTOPS.md#a-desktop-that-is-not-root) needs one more group for its user.

## Plasma and Plasma Mobile

The whole desktop draws with the kgsl OpenGL driver. The [renderer](../../GPU.md#who-draws-now) then reads `FD` and the GPU's number, such as `FD610`.

- **`MESA_LOADER_DRIVER_OVERRIDE=kgsl`** picks that Mesa's kgsl OpenGL driver, which KWin draws with.
- **`MESA_DRI3_DISABLE_PRESENT_WAIT_FENCE=0`** makes programs wait for their own GPU work before handing a
  picture over. Without it KWin showed Firefox's old frames now and then.
- **`DMD_VA_BO_SYNC=0`** switches off a cache flush that gave every program under KWin every second refresh.
  The flush is there for that Mesa's video bridge, which was not tried with it off.

Measurements are in [Devices](../../DEVICES.md#the-guests-mesa-settings-measured).

### Zink instead

[turnip-zink.conf](turnip-zink.conf) puts the whole desktop on Zink, OpenGL over Turnip. On an Adreno 610 KWin drew with
"zink Vulkan 1.3 (Turnip Adreno 610)". Which of the two is faster was not measured. It takes the place of
`DESKTOP_GPU=turnip`, so take that line out of the app. In the container, as root:

```
curl -fL --create-dirs -o /etc/systemd/system/zygone-desktop.service.d/turnip-zink.conf https://raw.githubusercontent.com/ravindu644/zygone/main/docs/gpu/turnip/turnip-zink.conf
```

Its `MESA_VK_DEVICE_SELECT_FORCE_DEFAULT_DEVICE_DRI3=1` matters: without it Zink looks for the Vulkan device
of Zygone's display node, Turnip on kgsl has none, and KWin composites on llvmpipe with its animations off. On
Arch, lfdevs' Turnip `1:27.0.0-94` does not load: it needs `libdisplay-info.so.3`, and Arch has only `.so.4`. Their
release [`r2` of 20261129](https://github.com/lfdevs/mesa-for-android-container/releases/tag/mesa-27.0.0-devel-20261129-r2)
should fix it ([#143](https://github.com/lfdevs/mesa-for-android-container/issues/143)). The kgsl driver does not need it.

## XFCE and other X11 programs

Before its release [`r2` of 20261129](https://github.com/lfdevs/mesa-for-android-container/releases/tag/mesa-27.0.0-devel-20261129-r2),
that Mesa marks its pictures for [Termux:X11](https://github.com/termux/termux-x11) only. Xwayland refuses them, and an
X11 OpenGL program on the kgsl driver dies with `X error: 11`
([#142](https://github.com/lfdevs/mesa-for-android-container/issues/142)). `r2` has a fix, which was not tried here. This
works with both:

- **XFCE and other X11 desktops:** `DESKTOP_GPU=turnip` gives the kgsl driver to Xwayland alone. The desktop's programs
  then run on Zink over Turnip. Full-screen glxgears on an Adreno 610: 84 FPS, against 50 on llvmpipe. EGL-on-X11
  programs such as `es2gears_x11` stay on llvmpipe.
- **Plasma and Plasma Mobile:** programs started from the desktop inherit the kgsl driver. Start an X11 OpenGL
  program without it, and it runs on Zink over Turnip (86 FPS in glxgears on an Adreno 610):

  ```
  env -u MESA_LOADER_DRIVER_OVERRIDE glxgears
  ```

---

Back to [GPU](../../GPU.md)
