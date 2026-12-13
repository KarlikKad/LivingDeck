Name:           livingdeck
Version:        0.2.8
Release:        1%{?dist}
Summary:        Fullscreen controller-friendly Linux app launcher
License:        MIT
URL:            https://github.com/KarlikKad/LivingDeck
Source0:        %{name}-%{version}.tar.gz

BuildRequires:  cmake
BuildRequires:  ninja-build
BuildRequires:  gcc-c++
BuildRequires:  SDL2-devel
BuildRequires:  SDL2_image-devel
BuildRequires:  SDL2_ttf-devel
BuildRequires:  json-devel
Requires:       curl

%description
LivingDeck is a fullscreen Linux app launcher designed for keyboard and
gamepad use. It supports binaries, AppImages, Flatpaks, and Snaps.

%prep
%setup -q

%build
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release \
    -DLIVINGDECK_VERSION=%{version} \
    -DCMAKE_INSTALL_PREFIX=%{_prefix}
cmake --build build

%install
DESTDIR=%{buildroot} cmake --install build

%files
%license LICENSE
%{_bindir}/livingdeck
%{_datadir}/applications/livingdeck.desktop
%{_datadir}/icons/hicolor/256x256/apps/livingdeck.png
%{_datadir}/metainfo/io.github.KarlikKad.LivingDeck.metainfo.xml

%changelog
* Mon Dec 07 2026 KarlikKad <KarlikKad@users.noreply.github.com> - 0.2.8-1
- Fix language preview hover handling with scaled mouse coordinates

* Mon Dec 07 2026 KarlikKad <KarlikKad@users.noreply.github.com> - 0.2.7-1
- Preview the selected language when hovering over the first-run language choices

* Mon Dec 07 2026 KarlikKad <KarlikKad@users.noreply.github.com> - 0.2.6-1
- Give the first-run language dialog more room and keep its controls separate

* Mon Dec 07 2026 KarlikKad <KarlikKad@users.noreply.github.com> - 0.2.5-1
- Wrap first-run language dialog text to prevent overlap

* Mon Dec 07 2026 KarlikKad <KarlikKad@users.noreply.github.com> - 0.2.4-1
- Add Czech translation and persistent first-run language selection
- Add language selectors to the English and Czech website

* Mon Dec 07 2026 KarlikKad <KarlikKad@users.noreply.github.com> - 0.2.3-1
- Default new installations to the light theme
- Embed AppImage update information and publish zsync sidecars

* Sun Dec 06 2026 KarlikKad <KarlikKad@users.noreply.github.com> - 0.2.2-1
- Allow multiple controllers to share the same cursor
