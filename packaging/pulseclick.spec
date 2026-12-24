%global debug_package %{nil}
%global source_date_epoch_from_changelog 0

Name:           pulseclick
Version:        %{pulse_version}
Release:        1%{?dist}
Summary:        Wayland autoclicker with independent left and right mouse buttons
License:        MIT
URL:            https://github.com/wkai343/PulseClick
Source0:        payload.tar
Requires:       qt6-qtdeclarative, qt6-qtwayland, qt6-qtsvg
Recommends:     xdg-desktop-portal, google-noto-sans-cjk-vf-fonts
Suggests:       layer-shell-qt

%description
PulseClick supports timed clicks and click multiplication for each mouse button.

%install
mkdir -p %{buildroot}
tar -xf %{SOURCE0} -C %{buildroot}

%files
%{_bindir}/pulseclick
%{_datadir}/applications/io.github.pulseclick.PulseClick.desktop
%{_datadir}/icons/hicolor/scalable/apps/io.github.pulseclick.PulseClick.svg
%license %{_datadir}/licenses/pulseclick
