Name:           veyra-studio
Version:        0.1.0
Release:        1%{?dist}
Summary:        Native video editor for Linux
License:        AGPL-3.0-only
URL:            https://veyra.studio
Source0:        %{name}-%{version}.tar.gz

BuildRequires:  cmake
BuildRequires:  ninja-build
BuildRequires:  gcc-c++
BuildRequires:  pkgconf-pkg-config
BuildRequires:  qt6-qtbase-devel
BuildRequires:  qt6-qtdeclarative-devel
BuildRequires:  qt6-qt5compat
BuildRequires:  qt6-qtsvg-devel
BuildRequires:  pkgconfig(libavformat)
BuildRequires:  pkgconfig(libavcodec)
BuildRequires:  pkgconfig(libavutil)
BuildRequires:  pkgconfig(libswscale)
BuildRequires:  pkgconfig(libswresample)
BuildRequires:  alsa-lib-devel
BuildRequires:  desktop-file-utils

Requires:       qt6-qtbase
Requires:       qt6-qtdeclarative
Requires:       qt6-qt5compat
Requires:       qt6-qtsvg
Requires:       alsa-lib
Requires:       hicolor-icon-theme

%description
Veyra Studio is a native video editor for Linux built with C++20, Qt 6 and
FFmpeg. It provides a multitrack timeline, real playback and export, creative
effects and transitions, direct canvas editing, captions, audio cleanup, a
music library, platform export presets, nine themes and a Portuguese
(Brazil) / English interface.

%prep
%autosetup -n %{name}-%{version}

%build
%cmake -G Ninja \
    -DCMAKE_BUILD_TYPE=Release \
    -DBUILD_TESTING=OFF
%cmake_build

%install
%cmake_install

%check
desktop-file-validate %{buildroot}%{_datadir}/applications/com.veyra.Studio.desktop

%post
update-desktop-database -q %{_datadir}/applications &>/dev/null || :
gtk-update-icon-cache -q -t -f %{_datadir}/icons/hicolor &>/dev/null || :

%postun
update-desktop-database -q %{_datadir}/applications &>/dev/null || :
gtk-update-icon-cache -q -t -f %{_datadir}/icons/hicolor &>/dev/null || :

%files
%{_bindir}/veyra-studio
%{_datadir}/applications/com.veyra.Studio.desktop
%{_datadir}/metainfo/com.veyra.Studio.metainfo.xml
%{_datadir}/icons/hicolor/scalable/apps/com.veyra.Studio.svg
%{_datadir}/doc/veyra-studio

%changelog
* Thu Dec 03 2026 Veyra Studio contributors <dev@veyra.studio> - 0.1.0-1
- Initial packaging for the editing and export release.
