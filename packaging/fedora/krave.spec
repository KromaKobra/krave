# Krave as a Fedora package, built from the checkout this file is in. From its root:
#
#     sudo dnf builddep packaging/fedora/krave.spec
#     rpmbuild -bb --build-in-place packaging/fedora/krave.spec
#     sudo dnf install ~/rpmbuild/RPMS/x86_64/krave-[0-9]*.rpm
#
# The build downloads Quilt (cmake/Quilt.cmake), so it needs the network. Mock and COPR
# have that turned off unless asked.

# Beside the other builds, in a folder git ignores.
%global _vpath_builddir build/rpm

Name:           krave
# Also in CMakeLists.txt, packaging/arch/PKGBUILD and packaging/nix/package.nix.
Version:        0.0.0
Release:        1%{?dist}
Summary:        Music visualizer that exports video
# There is no LICENSE file yet. Set this when there is one.
License:        LicenseRef-Unlicensed
URL:            https://github.com/KromaKobra/krave

BuildRequires:  cmake
BuildRequires:  desktop-file-utils
BuildRequires:  gcc-c++
BuildRequires:  git-core
BuildRequires:  ninja-build
BuildRequires:  cmake(Qt6Multimedia)
BuildRequires:  cmake(Qt6Quick)
BuildRequires:  cmake(Qt6ShaderTools)
BuildRequires:  cmake(Qt6Test)
BuildRequires:  qt6-qtbase-private-devel
# For the tests.
BuildRequires:  /usr/bin/ffmpeg

# The libraries are found by rpmbuild. These are what it cannot see: the QML that Qt loads
# while running, and a program. Asked for by path, so that RPM Fusion's ffmpeg does as well
# as Fedora's own.
Requires:       qt6-qtdeclarative%{?_isa}
Requires:       /usr/bin/ffmpeg
# Fedora's ffmpeg makes MP4 with this. Without it an empty stand-in can be installed
# instead, and only ProRes works.
Recommends:     openh264%{?_isa}
Recommends:     qt6-qtwayland%{?_isa}

%description
Krave turns a track into a music visualizer. Wire one up as a graph of nodes,
watch it play along live, and export it as a video.

%prep
# Nothing to unpack: --build-in-place builds the checkout itself.

%build
%cmake -G Ninja -DCMAKE_SKIP_INSTALL_RPATH=ON
%cmake_build

%install
%cmake_install

%check
desktop-file-validate %{buildroot}%{_datadir}/applications/krave.desktop
%ctest

%files
%doc README.md
%{_bindir}/krave
%{_datadir}/applications/krave.desktop
%{_datadir}/icons/hicolor/*/apps/krave.png
