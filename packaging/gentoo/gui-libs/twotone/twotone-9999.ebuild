# Copyright 2026 Konstantinas F. Pacevičius
# Distributed under the terms of the MIT license

EAPI=8

PYTHON_COMPAT=( python3_{11..14} )
inherit cmake python-any-r1 xdg

DESCRIPTION="A small library for programs with windows, in two colours, for X and Wayland"
# It has no address of its own yet. With one, it goes here, into EGIT_REPO_URI and SRC_URI.
HOMEPAGE="https://wiki.gentoo.org/wiki/No_homepage"

if [[ ${PV} == 9999 ]]; then
	inherit git-r3
	# Never used, see src_unpack. The eclass wants one before it looks at the override.
	EGIT_REPO_URI="https://twotone.invalid/twotone/toolkit.git"
else
	SRC_URI="${P}.tar.gz"
	RESTRICT="fetch"
	KEYWORDS="~amd64"
fi

# OFL: the bundled font.
LICENSE="MIT OFL-1.1"
SLOT="0"
IUSE="+X samplers static-libs test +truetype +wayland"
REQUIRED_USE="|| ( X wayland )"
RESTRICT+=" !test? ( test )"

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
		X? ( x11-base/xorg-server[xvfb] )
		wayland? (
			gui-apps/grim
			gui-wm/sway
			X? ( gui-wm/sway[X] )
		)
	)
"

pkg_nofetch() {
	einfo "There is no place for downloads yet. Make the file from the repository, and put it into"
	einfo "your DISTDIR:"
	einfo "    git archive --prefix=${P}/ -o ${P}.tar.gz v${PV}"
}

pkg_setup() {
	use test && python-any-r1_pkg_setup
}

src_unpack() {
	if [[ ${PV} == 9999 ]]; then
		[[ -n ${EGIT_OVERRIDE_REPO_TWOTONE_TOOLKIT} ]] ||
			die "Say where the repository is, in EGIT_OVERRIDE_REPO_TWOTONE_TOOLKIT"
		git-r3_src_unpack
	else
		default
	fi
}

src_configure() {
	local mycmakeargs=(
		-DCMAKE_INSTALL_DOCDIR="${EPREFIX}/usr/share/doc/${PF}"
		-DTWOTONE_DEMO=$(usex samplers)
		-DTWOTONE_TESTS=$(usex test)
		-DTWOTONE_TEST_MOUNTS=OFF # the sandbox forbids them
		-DTWOTONE_TRUETYPE=$(usex truetype)
		-DTWOTONE_WAYLAND=$(usex wayland)
		-DTWOTONE_X=$(usex X)
	)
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
