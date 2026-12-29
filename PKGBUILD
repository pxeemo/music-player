# Maintainer: pxeemo <pxeemo@gmail.com>

pkgname=karaoke-git
_pkgname=karaoke
_srcname=music-player
pkgver=r80.f7ab49b
pkgrel=1
pkgdesc="Qt 6 / QML music player with synced and karaoke lyrics"
arch=('x86_64' 'aarch64')
url="https://github.com/pxeemo/music-player"
license=('unknown')
depends=(
    'gstreamer'
    'gst-plugins-base-libs'
    'gst-plugins-base'
    'gst-plugins-good'
    'qt6-base>=6.8'
    'qt6-declarative>=6.8'
    'qt6mpris'
    'taglib>=2.0'
)
makedepends=(
    'cmake'
    'ninja'
    'pkgconf'
    'qt6-shadertools>=6.8'
)
optdepends=(
    'gst-plugins-bad: additional audio codecs such as AAC'
    'gst-plugins-ugly: additional audio codecs'
    'gst-libav: FFmpeg-based audio codec support'
    'gst-plugin-pipewire: PipeWire audio output'
)
provides=("$_pkgname")
conflicts=("$_pkgname")
source=("git+https://github.com/pxeemo/music-player.git#branch=main")
sha256sums=('SKIP')

pkgver() {
    cd "$srcdir/$_srcname"
    printf 'r%s.%s' "$(git rev-list --count HEAD)" "$(git rev-parse --short HEAD)"
}

build() {
    cd "$srcdir/$_srcname"
    cmake -S . -B build -G Ninja \
        -DCMAKE_BUILD_TYPE=None \
        -DCMAKE_INSTALL_PREFIX=/usr \
        -DCMAKE_CXX_FLAGS="${CXXFLAGS}"
    cmake --build build
}

package() {
    cd "$srcdir/$_srcname"
    install -Dm755 build/karaoke "$pkgdir/usr/bin/$_pkgname"
}
