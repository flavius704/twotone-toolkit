# Copyright 2026 Konstantinas F. Pacevičius
# Distributed under the terms of the MIT license

EAPI=8

PYTHON_COMPAT=( python3_{11..14} )
inherit cmake python-any-r1 xdg

DESCRIPTION="A small library for programs with windows, in two colours, for X and Wayland"
HOMEPAGE="https://github.com/flavius704/twotone-toolkit"

if [[ ${PV} == 9999 ]]; then
	inherit git-r3
	EGIT_REPO_URI="https://github.com/flavius704/twotone-toolkit.git"
else
	SRC_URI="https://github.com/flavius704/twotone-toolkit/archive/refs/tags/v${PV}.tar.gz -> ${P}.tar.gz"
	S="${WORKDIR}/twotone-toolkit-${PV}"
	KEYWORDS="~amd64"
fi

# OFL: the bundled font.
LICENSE="MIT OFL-1.1"
SLOT="0"
IUSE="+X samplers static-libs test +truetype +wayland"
REQUIRED_USE="|| ( X wayland )"
RESTRICT="!test? ( test )"

# fontconfig and freetype are loaded when a program first asks for a font of the system.
RDEPEND="
	X? ( x11-libs/libX11 )
	truetype? (
		media-libs/fontconfig
		media-libs/freetype:2
	)
	wayland? (
		dev-libs/wayland
		x11-libs/libxkbcommon
	)
"
DEPEND="
	${RDEPEND}
	wayland? ( dev-libs/wayland-protocols )
"
# The tests start servers of their own, which show nothing on a screen.
BDEPEND="
	virtual/pkgconfig
	wayland? ( dev-util/wayland-scanner )
	test? (
		${PYTHON_DEPS}
		X? (
			x11-apps/setxkbmap
			x11-base/xorg-server[xvfb]
			x11-libs/libXtst
			x11-misc/xclip
			x11-wm/icewm
			x11-wm/twm
		)
		wayland? (
			gui-apps/grim
			gui-apps/wl-clipboard
			gui-wm/sway
			X? ( gui-wm/sway[X] )
		)
	)
"

pkg_setup() {
	use test && python-any-r1_pkg_setup
}

src_configure() {
	local mycmakeargs=(
		-DCMAKE_INSTALL_DOCDIR="${EPREFIX}/usr/share/doc/${PF}"
		-DTWOTONE_DEMO=$(usex samplers)
		-DTWOTONE_TESTS=$(usex test)
		-DTWOTONE_TRUETYPE=$(usex truetype)
		-DTWOTONE_WAYLAND=$(usex wayland)
		-DTWOTONE_X=$(usex X)
	)
	# The sandbox forbids mounts.
	use test && mycmakeargs+=( -DTWOTONE_TEST_MOUNTS=OFF )
	cmake_src_configure
}

src_install() {
	cmake_src_install
	# The documents link to each other, and the examples are there to be compiled.
	docompress -x /usr/share/doc/${PF}
	if ! use static-libs; then
		find "${ED}" -name '*.a' -delete || die
	fi
}
