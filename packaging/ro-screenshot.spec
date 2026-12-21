%global debug_package %{nil}

Name:           ro-screenshot
Version:        1.0.2
Release:        1%{?dist}
Summary:        Screenshot capture, annotation and library application for Ro-ASD
License:        GPL-3.0-or-later
URL:            https://github.com/Project-Ro-ASD/ro-ScreenShot
Source0:        %{name}-%{version}.tar.gz

BuildRequires:  cmake >= 3.22
BuildRequires:  ninja-build
BuildRequires:  gcc-c++
BuildRequires:  python3
BuildRequires:  qt6-qtbase-devel
BuildRequires:  qt6-qtdeclarative-devel
BuildRequires:  qt6-qtmultimedia-devel
BuildRequires:  qt6-qtsvg-devel
BuildRequires:  desktop-file-utils
BuildRequires:  appstream
# %%check: the test suite runs headless; WebP export needs the image format plugins.
BuildRequires:  qt6-qtbase-gui
BuildRequires:  qt6-qtimageformats
# %%check: dbus-run-session gives the D-Bus tests a private session bus.
BuildRequires:  dbus-daemon

# QML modules are loaded at run time, so RPM cannot detect them.
Requires:       qt6-qtdeclarative%{?_isa}
Requires:       qt6-qtsvg%{?_isa}
Requires:       qt6-qtmultimedia%{?_isa}
# WebP and other export formats.
Requires:       qt6-qtimageformats%{?_isa}
Requires:       hicolor-icon-theme
# Wayland captures go through org.freedesktop.portal.Screenshot (xdg-desktop-portal-kde on Plasma).
Requires:       xdg-desktop-portal
# Optional helpers found on PATH at run time: text recognition, QR codes, PNG/WebP optimisation,
# screen recording and the shutter sound.
Suggests:       tesseract
Suggests:       zbar
Suggests:       optipng
Suggests:       libwebp-tools
Suggests:       ffmpeg-free
Suggests:       libcanberra-gtk3

%description
ro-ScreenShot is the screenshot application of Ro-ASD. It captures a region,
a window or the whole screen through the desktop portal, offers an annotation
editor and keeps every capture in a searchable local library. Other
applications can start captures over D-Bus (org.ro_asd.ScreenShot).

%prep
%autosetup

%build
%cmake -GNinja -DBUILD_TESTING=ON -DRO_SCREENSHOT_VERSION=%{version}
%cmake_build

%install
%cmake_install

%check
desktop-file-validate %{buildroot}%{_datadir}/applications/org.ro_asd.ro_screenshot.desktop
appstreamcli validate --no-net %{buildroot}%{_metainfodir}/org.ro_asd.ro_screenshot.metainfo.xml
python3 tools/sync-theme.py --check
python3 tools/validate-theme.py
test "$(QT_QPA_PLATFORM=offscreen %{buildroot}%{_bindir}/ro-screenshot --version)" = "ro-screenshot %{version}"
# Tests use the trash and runtime folders of a throwaway home, never the builder's.
export HOME="$PWD/check-home" XDG_DATA_HOME="$PWD/check-home/.local/share" \
       XDG_RUNTIME_DIR="$PWD/check-runtime" TMPDIR="$PWD/check-tmp" QT_QPA_PLATFORM=offscreen
mkdir -p -m 700 "$XDG_DATA_HOME/Trash/files" "$XDG_DATA_HOME/Trash/info" "$XDG_RUNTIME_DIR" "$TMPDIR"
# Root ignores directory permissions, so the "not writable" case cannot fail as root
# (rpmbuild in CI containers). The build job of ci.yml runs that test as a normal user.
skip=
if [ "$(id -u)" = 0 ]; then skip="-E ^test_safe_image_io$"; fi
ctest --test-dir %{__cmake_builddir} --output-on-failure --timeout 300 $skip

%files
%license LICENSE
%doc README.md CHANGELOG.md
%{_bindir}/ro-screenshot
%{_datadir}/applications/org.ro_asd.ro_screenshot.desktop
%{_datadir}/icons/hicolor/scalable/apps/org.ro_asd.ro_screenshot.svg
%{_metainfodir}/org.ro_asd.ro_screenshot.metainfo.xml

%changelog
* Tue Dec 22 2026 Project Ro-ASD <noreply@ro-asd.org> - 1.0.2-1
- Fix a crash when the tray instance was asked to open the library or settings, or to quit
- Remove the desktop portal's own copy of each capture
- One notification per capture; language and light/dark theme follow the system

* Thu Dec 17 2026 Project Ro-ASD <noreply@ro-asd.org> - 1.0.1-1
- Display name follows the system language: Screenshot / Ekran Görüntüsü

* Tue Dec 15 2026 Project Ro-ASD <noreply@ro-asd.org> - 1.0.0-1
- First Ro-ASD package
