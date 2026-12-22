# Packs the ready-made tree (its own Qt included), so one package serves Fedora, RHEL 10 and openSUSE.
Name:           openpresenter
Version:        %{ver}
Release:        1
Summary:        Presentation software for churches and live events
License:        GPL-3.0-or-later
URL:            https://github.com/GeesmoKoK/openpresenter
AutoReqProv:    no
Requires:       hicolor-icon-theme %{needs}
%global debug_package %{nil}
%global __os_install_post %{nil}
%global _build_id_links none

%description
Shows lyrics, Bible verses, media, timers, messages and stage screens. Opens and writes ProPresenter 7 documents.

%install
mkdir -p %{buildroot}/opt %{buildroot}/usr/bin %{buildroot}/usr/share/applications %{buildroot}/usr/share/icons/hicolor/256x256/apps
cp -a %{tree} %{buildroot}/opt/openpresenter
echo rpm > %{buildroot}/opt/openpresenter/package-type
ln -s /opt/openpresenter/bin/openpresenter %{buildroot}/usr/bin/openpresenter
cp %{src}/packaging/linux/openpresenter.desktop %{buildroot}/usr/share/applications/
cp %{src}/src/icon.png %{buildroot}/usr/share/icons/hicolor/256x256/apps/openpresenter.png

%files
/opt/openpresenter
/usr/bin/openpresenter
/usr/share/applications/openpresenter.desktop
/usr/share/icons/hicolor/256x256/apps/openpresenter.png
