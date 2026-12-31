# CloudClean distribution notices

CloudClean source code, including the animation engine, and original application artwork are distributed under [GPL-3.0-only](LICENSE). Source for releases is published at https://github.com/Limit-fly/CloudClean/tags. Match the program version to the corresponding tag.

The 11 illustrated backgrounds in `assets/scenes/12.png` and `assets/scenes/13.jpg` through `assets/scenes/22.jpg` were supplied by the project maintainer for the v1.11.0 themes. Third-party illustrations, characters and series names remain the property of their respective rights holders. The source code license does not grant rights to reuse those illustrations.

v1.11.0 新增的 11 张插画由项目维护者提供，涉及《火影忍者》《凡人修仙传》《灵笼》《犬夜叉》《海贼王》。相关插画、角色及名称的权利归各自权利人。代码的 GPL 许可不授予第三方插画的再使用权。

The portable Windows archive dynamically loads the following unmodified libraries. Their own licenses remain applicable. They may be replaced with compatible builds. The package includes license texts under `licenses/`.

- Qt 6.12.0 Core, Network, Gui, Widgets, SVG and Windows plugins. Copyright The Qt Company Ltd. and other contributors. Qt source and bundled third-party notices are available in the corresponding [Qt source distributions](https://download.qt.io/archive/qt/6.12/6.12.0/submodules/) for qtbase and qtsvg. See also the included Qt software bills of materials and [Qt licensing](https://doc.qt.io/qt-6/licensing.html).
- GCC 13.1 runtime libraries libstdc++ and libgcc. Copyright Free Software Foundation, Inc. and contributors. [GCC 13.1 sources](https://ftp.gnu.org/gnu/gcc/gcc-13.1.0/) and the GCC Runtime Library Exception are applicable.
- MinGW-w64 runtime and winpthreads. See the bundled notices and [upstream source](https://sourceforge.net/projects/mingw-w64/files/).

The Windows integration tests download upstream application installers only inside disposable Windows VMs. These programs and the BCU, WinDirStat and BleachBit projects are not bundled with CloudClean. See [implementation references](docs/windows-integration.md).

The single-file Windows installer is built using [Inno Setup](https://jrsoftware.org/) 7.1.1, copyright Jordan Russell and Martijn Laan. Its installer and uninstaller retain their original notices. The portable ZIP does not include Inno Setup.
